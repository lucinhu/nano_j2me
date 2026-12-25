/*
 * nano_j2me - src/midp/nj_lib_siemens.c
 *
 * Siemens' `com.siemens.mp.color_game` and `com.siemens.mp.game` classes.
 *
 * WHY THIS EXISTS
 * ---------------
 * The `resource:` Connector scheme fix let Wizardry load its data files, and
 * it then died on `NoClassDefFoundError: com/siemens/mp/game/Light`.  The
 * title renders its screens through Siemens' layer manager: Layers and
 * Sprites composited by a LayerManager, with ExtendedImage for the direct
 * screen blits and Light for the screen backlight.  A device that has no
 * light sensor is a normal device, but a title that asks for this API should
 * get a working compositor, not a linkage error that aborts its game thread.
 *
 * WHAT IS IMPLEMENTED
 * -------------------
 * The Siemens classes used by the corpus are built in from C rather than
 * bundled as class files.  This file starts with the original color_game
 * and game subset (Layer, LayerManager, Sprite, ExtendedImage, Light) and
 * also provides the later compatibility surface:
 *
 *   - com/siemens/mp/game: TiledBackground, GraphicObject/Manager, Vibrator,
 *     Sound, Melody, MelodyComposer
 *   - com/siemens/mp/color_game: TiledLayer and GameCanvas
 *   - com/siemens/mp/ui: Image bitmap helpers
 *   - com/siemens/mp/io: File, Connection and ConnectionListener
 *   - com/siemens/mp/gsm: SMS; com/siemens/mp/misc: Debug, NativeMem,
 *     StringConverter
 *   - com/siemens/mp/media: Manager/Player/Control/Controllable/VolumeControl/
 *     PlayerListener/MediaException, plus the Vodafone/Samsung/Motorola
 *     compatibility wrappers that titles share with the Siemens API.
 *
 * LayerManager reproduces the reference paint order (last layer first,
 * visible layers only) and clip/translate bookkeeping.  Sprite reproduces
 * the frame grid, ExtendedImage the direct screen blits, GraphicObjectManager
 * the packed 1bpp texture layout, and ui.Image the RGB/BMP helpers.
 * Light's two static calls are documented no-ops, as is Vibrator.  Tiled
 * layers reuse the runtime's TiledLayer/TiledBackground semantics rather
 * than copying the reference implementation.
 *
 * What is missing from the reference is deliberately limited: Sprite frame
 * sequences, collision rectangles and transforms are not referenced by the
 * corpus and would only add untested surface.  A title that calls them gets
 * NoSuchMethodError at its own call site, which is visible in a log rather
 * than an aborting linkage error at load time.
 */
#include "nj_midp.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>

#define NJFN(name) NJ_NATIVE_FN(name)

#define NJ_C_SILAYER  "com/siemens/mp/color_game/Layer"
#define NJ_C_SILMGR   "com/siemens/mp/color_game/LayerManager"
#define NJ_C_SISPRITE "com/siemens/mp/color_game/Sprite"
#define NJ_C_SIXIMG   "com/siemens/mp/game/ExtendedImage"
#define NJ_C_SILIGHT  "com/siemens/mp/game/Light"
#define NJ_C_IMAGE    "javax/microedition/lcdui/Image"
#define NJ_C_GRAPHICS "javax/microedition/lcdui/Graphics"
#define NJ_C_VECTOR   "java/util/Vector"
#define NJ_C_CANVAS   "javax/microedition/lcdui/Canvas"

/* Reference values: Graphics.TOP and Graphics.LEFT. */
#define SIEMENS_ANCHOR_TOP_LEFT 20

static nj_field *siemens_f(nj_vm *vm, const char *cls, const char *name,
                           const char *desc, int is_static)
{
    return nj_field_lookup(vm, cls, name, desc, is_static);
}

static int si_image_is_2bpp(nj_vm *vm, nj_ref img)
{
    nj_field *f = siemens_f(vm, NJ_C_IMAGE, NJ_F_IMG_2BPP, "Z", 0);
    return (f && img) ? (nj_iget(vm, img, f) != 0) : 0;
}

static void si_image_set_2bpp(nj_vm *vm, nj_ref img, int on)
{
    nj_field *f = siemens_f(vm, NJ_C_IMAGE, NJ_F_IMG_2BPP, "Z", 0);
    if (f && img) {
        nj_iput(vm, img, f, on ? 1 : 0);
    }
}

static nj_ref siemens_vector_new(nj_vm *vm)
{
    nj_u4 mark;
    nj_ref v;

    mark = nj_root_mark(vm);
    v = nj_root(vm, nj_object_new(vm, NJ_C_VECTOR));
    if (!v) {
        nj_root_release(vm, mark);
        return NULL;
    }
    if (nj_call_special(vm, v, NJ_C_VECTOR, "<init>", "()V", NULL, NULL)
        != NJ_OK) {
        nj_root_release(vm, mark);
        return NULL;
    }
    nj_root_release(vm, mark);
    return v;
}

/* ------------------------------------------------------------------ */
/* Layer                                                               */
/* ------------------------------------------------------------------ */
static void layer_set_int(nj_vm *vm, nj_ref self, const char *name, nj_s4 v)
{
    nj_field *f = siemens_f(vm, NJ_C_SILAYER, name, "I", 0);
    if (f) {
        nj_iput(vm, self, f, v);
    }
}

static nj_s4 layer_get_int(nj_vm *vm, nj_ref self, const char *name)
{
    nj_field *f = siemens_f(vm, NJ_C_SILAYER, name, "I", 0);
    return f ? nj_iget(vm, self, f) : 0;
}

static void layer_set_visible(nj_vm *vm, nj_ref self, int on)
{
    nj_field *f = siemens_f(vm, NJ_C_SILAYER, "visible", "Z", 0);
    if (f) {
        nj_iput(vm, self, f, on ? 1 : 0);
    }
}

NJFN(siemens_layer_init)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 w = NJ_ARG_INT(args, 0), h = NJ_ARG_INT(args, 1);

    if (w < 0 || h < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative layer size");
    }
    layer_set_int(vm, self, "x", 0);
    layer_set_int(vm, self, "y", 0);
    layer_set_int(vm, self, "width", w);
    layer_set_int(vm, self, "height", h);
    layer_set_visible(vm, self, 1);
    return NJ_OK;
}

NJFN(siemens_layer_init_image)
{
    nj_ref self = NJ_THIS(args), img = NJ_ARG_REF(args, 0);
    int w = 0, h = 0;

    if (!img) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    if (!nj_midp_image_size(vm, img, &w, &h) || w < 0 || h < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "not an image");
    }
    layer_set_int(vm, self, "x", 0);
    layer_set_int(vm, self, "y", 0);
    layer_set_int(vm, self, "width", w);
    layer_set_int(vm, self, "height", h);
    layer_set_visible(vm, self, 1);
    return NJ_OK;
}

NJFN(siemens_layer_set_position)
{
    nj_ref self = NJ_THIS(args);
    layer_set_int(vm, self, "x", NJ_ARG_INT(args, 0));
    layer_set_int(vm, self, "y", NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(siemens_layer_move)
{
    nj_ref self = NJ_THIS(args);
    layer_set_int(vm, self, "x",
                  layer_get_int(vm, self, "x") + NJ_ARG_INT(args, 0));
    layer_set_int(vm, self, "y",
                  layer_get_int(vm, self, "y") + NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(siemens_layer_get_x)
{
    ret->i = layer_get_int(vm, NJ_THIS(args), "x");
    return NJ_OK;
}

NJFN(siemens_layer_get_y)
{
    ret->i = layer_get_int(vm, NJ_THIS(args), "y");
    return NJ_OK;
}

NJFN(siemens_layer_get_width)
{
    ret->i = layer_get_int(vm, NJ_THIS(args), "width");
    return NJ_OK;
}

NJFN(siemens_layer_get_height)
{
    ret->i = layer_get_int(vm, NJ_THIS(args), "height");
    return NJ_OK;
}

NJFN(siemens_layer_set_visible)
{
    layer_set_visible(vm, NJ_THIS(args), NJ_ARG_INT(args, 0) ? 1 : 0);
    return NJ_OK;
}

NJFN(siemens_layer_is_visible)
{
    nj_field *f = siemens_f(vm, NJ_C_SILAYER, "visible", "Z", 0);
    ret->i = f ? (nj_iget(vm, NJ_THIS(args), f) != 0) : 0;
    return NJ_OK;
}

NJFN(siemens_layer_set_width)
{
    nj_s4 w = NJ_ARG_INT(args, 0);
    if (w < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative layer width");
    }
    layer_set_int(vm, NJ_THIS(args), "width", w);
    return NJ_OK;
}

NJFN(siemens_layer_set_height)
{
    nj_s4 h = NJ_ARG_INT(args, 0);
    if (h < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative layer height");
    }
    layer_set_int(vm, NJ_THIS(args), "height", h);
    return NJ_OK;
}

/* Layer declares paint() abstract in the reference API.  Nothing in the
 * corpus calls it on a bare Layer, but a Java subclass that forgets to
 * override it should get a clear Java exception rather than a crash. */
NJFN(siemens_layer_paint)
{
    return nj_throw(vm, "java/lang/UnsupportedOperationException",
                    "Layer.paint is abstract");
}

/* ------------------------------------------------------------------ */
/* LayerManager                                                        */
/* ------------------------------------------------------------------ */
static nj_ref lm_layers(nj_vm *vm, nj_ref self, int create)
{
    nj_field *f = siemens_f(vm, NJ_C_SILMGR, "layers", "L" NJ_C_VECTOR ";", 0);
    nj_ref v;

    if (!f) {
        return NULL;
    }
    v = nj_field_read_ref(vm, self, f);
    if (!v && create) {
        v = siemens_vector_new(vm);
        if (v) {
            nj_field_write_ref(vm, self, f, v);
        }
    }
    return v;
}

static nj_s4 lm_get_int(nj_vm *vm, nj_ref self, const char *name)
{
    nj_field *f = siemens_f(vm, NJ_C_SILMGR, name, "I", 0);
    return f ? nj_iget(vm, self, f) : 0;
}

static void lm_set_int(nj_vm *vm, nj_ref self, const char *name, nj_s4 v)
{
    nj_field *f = siemens_f(vm, NJ_C_SILMGR, name, "I", 0);
    if (f) {
        nj_iput(vm, self, f, v);
    }
}

NJFN(siemens_lm_init)
{
    nj_ref self = NJ_THIS(args);

    lm_set_int(vm, self, "viewX", 0);
    lm_set_int(vm, self, "viewY", 0);
    lm_set_int(vm, self, "viewWidth", 0x7FFFFFFF);
    lm_set_int(vm, self, "viewHeight", 0x7FFFFFFF);
    return NJ_OK;
}

static nj_status lm_remove_impl(nj_vm *vm, nj_ref self, nj_ref layer)
{
    nj_ref vec;
    nj_value a[1];
    nj_s4 index;
    nj_u4 mark;

    if (!layer) {
        return nj_throw(vm, "java/lang/NullPointerException", "layer");
    }
    vec = lm_layers(vm, self, 0);
    if (!vec) {
        return NJ_OK;
    }
    mark = nj_root_mark(vm);
    vec = nj_root(vm, vec);
    layer = nj_root(vm, layer);
    a[0].r = layer;
    index = nj_call_int(vm, vec, NJ_C_VECTOR, "indexOf",
                        "(Ljava/lang/Object;)I", a);
    if (index >= 0 && !nj_has_exception(vm)) {
        a[0].i = index;
        (void)nj_call(vm, vec, NJ_C_VECTOR, "removeElementAt", "(I)V", a, NULL);
    }
    nj_root_release(vm, mark);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_lm_append)
{
    nj_ref self = NJ_THIS(args), layer = NJ_ARG_REF(args, 0);
    nj_ref vec;
    nj_value a[1];
    nj_u4 mark;
    nj_status st;

    st = lm_remove_impl(vm, self, layer);
    if (st != NJ_OK) {
        return st;
    }
    vec = lm_layers(vm, self, 1);
    if (!vec) {
        return NJ_ERR;
    }
    mark = nj_root_mark(vm);
    vec = nj_root(vm, vec);
    layer = nj_root(vm, layer);
    a[0].r = layer;
    (void)nj_call(vm, vec, NJ_C_VECTOR, "addElement",
                  "(Ljava/lang/Object;)V", a, NULL);
    nj_root_release(vm, mark);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_lm_insert)
{
    nj_ref self = NJ_THIS(args), layer = NJ_ARG_REF(args, 0);
    nj_s4 index = NJ_ARG_INT(args, 1);
    nj_ref vec;
    nj_value a[2];
    nj_u4 mark;
    nj_s4 n;
    nj_status st;

    /* Reference semantics: the index must be in [0, size]. */
    vec = lm_layers(vm, self, 0);
    n = vec ? nj_call_int(vm, vec, NJ_C_VECTOR, "size", "()I", NULL) : 0;
    if (vec && nj_has_exception(vm)) {
        return NJ_ERR;
    }
    if (index < 0 || index > n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "layer index");
    }
    st = lm_remove_impl(vm, self, layer);
    if (st != NJ_OK) {
        return st;
    }
    vec = lm_layers(vm, self, 1);
    if (!vec) {
        return NJ_ERR;
    }
    mark = nj_root_mark(vm);
    vec = nj_root(vm, vec);
    layer = nj_root(vm, layer);
    a[0].i = index;
    a[1].r = layer;
    (void)nj_call(vm, vec, NJ_C_VECTOR, "insertElementAt",
                  "(Ljava/lang/Object;I)V", a, NULL);
    nj_root_release(vm, mark);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_lm_get_layer)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 index = NJ_ARG_INT(args, 0);
    nj_ref vec = lm_layers(vm, self, 0);
    nj_value a[1];
    nj_s4 n = 0;

    if (vec) {
        n = nj_call_int(vm, vec, NJ_C_VECTOR, "size", "()I", NULL);
        if (nj_has_exception(vm)) {
            return NJ_ERR;
        }
    }
    if (index < 0 || index >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "layer index");
    }
    a[0].i = index;
    ret->r = nj_call_ref(vm, vec, NJ_C_VECTOR, "elementAt",
                         "(I)Ljava/lang/Object;", a);
    return ret->r ? NJ_OK : NJ_ERR;
}

NJFN(siemens_lm_get_size)
{
    nj_ref vec = lm_layers(vm, NJ_THIS(args), 0);
    ret->i = vec ? nj_call_int(vm, vec, NJ_C_VECTOR, "size", "()I", NULL) : 0;
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_lm_remove)
{
    return lm_remove_impl(vm, NJ_THIS(args), NJ_ARG_REF(args, 0));
}

/* Graphics helpers used by the reference paint algorithm. */
static nj_status g_call_int(nj_vm *vm, nj_ref g, const char *name,
                            nj_s4 *out)
{
    nj_s4 v = nj_call_int(vm, g, NJ_C_GRAPHICS, name, "()I", NULL);
    if (nj_has_exception(vm)) {
        return NJ_ERR;
    }
    *out = v;
    return NJ_OK;
}

static nj_status g_call4(nj_vm *vm, nj_ref g, const char *name,
                         nj_s4 a0, nj_s4 a1, nj_s4 a2, nj_s4 a3)
{
    nj_value a[4];

    a[0].i = a0;
    a[1].i = a1;
    a[2].i = a2;
    a[3].i = a3;
    (void)nj_call(vm, g, NJ_C_GRAPHICS, name, "(IIII)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

static nj_status g_call2(nj_vm *vm, nj_ref g, const char *name,
                         nj_s4 a0, nj_s4 a1)
{
    nj_value a[2];

    a[0].i = a0;
    a[1].i = a1;
    (void)nj_call(vm, g, NJ_C_GRAPHICS, name, "(II)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_lm_paint)
{
    nj_ref self = NJ_THIS(args), g = NJ_ARG_REF(args, 0);
    nj_ref vec;
    nj_s4 px = NJ_ARG_INT(args, 1), py = NJ_ARG_INT(args, 2);
    nj_s4 clipX = 0, clipY = 0, clipW = 0, clipH = 0;
    nj_s4 viewX, viewY, viewW, viewH, n = 0, i;
    nj_u4 mark;
    nj_status st = NJ_OK;

    if (!g) {
        return nj_throw(vm, "java/lang/NullPointerException", "graphics");
    }
    vec = lm_layers(vm, self, 0);
    if (vec) {
        n = nj_call_int(vm, vec, NJ_C_VECTOR, "size", "()I", NULL);
        if (nj_has_exception(vm)) {
            return NJ_ERR;
        }
    }
    viewX = lm_get_int(vm, self, "viewX");
    viewY = lm_get_int(vm, self, "viewY");
    viewW = lm_get_int(vm, self, "viewWidth");
    viewH = lm_get_int(vm, self, "viewHeight");

    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    g = nj_root(vm, g);
    if (vec) {
        vec = nj_root(vm, vec);
    }

    /* Reference save/restore: translate by (x - viewX, y - viewY), clip to
     * the view window, draw last-to-first, then restore both. */
    if (g_call_int(vm, g, "getClipX", &clipX) != NJ_OK ||
        g_call_int(vm, g, "getClipY", &clipY) != NJ_OK ||
        g_call_int(vm, g, "getClipWidth", &clipW) != NJ_OK ||
        g_call_int(vm, g, "getClipHeight", &clipH) != NJ_OK ||
        g_call2(vm, g, "translate", px - viewX, py - viewY) != NJ_OK ||
        g_call4(vm, g, "clipRect", viewX, viewY, viewW, viewH) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }

    for (i = n; --i >= 0;) {
        nj_u4 m2 = nj_root_mark(vm);
        nj_value a[1];
        nj_ref layer;
        nj_field *vis;
        int visible = 0;

        if (!vec) {
            break;
        }
        a[0].i = i;
        layer = nj_call_ref(vm, vec, NJ_C_VECTOR, "elementAt",
                            "(I)Ljava/lang/Object;", a);
        if (!layer || nj_has_exception(vm)) {
            nj_root_release(vm, m2);
            st = NJ_ERR;
            break;
        }
        layer = nj_root(vm, layer);
        vis = siemens_f(vm, NJ_C_SILAYER, "visible", "Z", 0);
        if (vis) {
            visible = (nj_iget(vm, layer, vis) != 0);
        }
        if (visible) {
            nj_value ga[1];
            ga[0].r = g;
            (void)nj_call(vm, layer, nj_ref_class_name(layer), "paint",
                          "(L" NJ_C_GRAPHICS ";)V", ga, NULL);
            if (nj_has_exception(vm)) {
                nj_root_release(vm, m2);
                st = NJ_ERR;
                break;
            }
        }
        nj_root_release(vm, m2);
    }

    if (st == NJ_OK) {
        if (g_call2(vm, g, "translate", -px + viewX, -py + viewY) != NJ_OK ||
            g_call4(vm, g, "setClip", clipX, clipY, clipW, clipH) != NJ_OK) {
            st = NJ_ERR;
        }
    }
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_lm_set_view)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 w = NJ_ARG_INT(args, 2), h = NJ_ARG_INT(args, 3);

    if (w < 0 || h < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative view window");
    }
    lm_set_int(vm, self, "viewX", NJ_ARG_INT(args, 0));
    lm_set_int(vm, self, "viewY", NJ_ARG_INT(args, 1));
    lm_set_int(vm, self, "viewWidth", w);
    lm_set_int(vm, self, "viewHeight", h);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Sprite                                                              */
/* ------------------------------------------------------------------ */
static nj_s4 sprite_get_int(nj_vm *vm, nj_ref self, const char *name)
{
    nj_field *f = siemens_f(vm, NJ_C_SISPRITE, name, "I", 0);
    return f ? nj_iget(vm, self, f) : 0;
}

static void sprite_set_int(nj_vm *vm, nj_ref self, const char *name, nj_s4 v)
{
    nj_field *f = siemens_f(vm, NJ_C_SISPRITE, name, "I", 0);
    if (f) {
        nj_iput(vm, self, f, v);
    }
}

static nj_ref sprite_image(nj_vm *vm, nj_ref self)
{
    nj_field *f = siemens_f(vm, NJ_C_SISPRITE, "sourceImage",
                            "L" NJ_C_IMAGE ";", 0);
    return f ? nj_field_read_ref(vm, self, f) : NULL;
}

static nj_status sprite_init(nj_vm *vm, nj_ref self, nj_ref img,
                             nj_s4 fw, nj_s4 fh)
{
    int iw = 0, ih = 0;
    nj_s4 frames;
    nj_u4 mark;

    if (!img) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    if (!nj_midp_image_size(vm, img, &iw, &ih) || iw <= 0 || ih <= 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "sprite image has no pixels");
    }
    if (fw < 1 || fh < 1 || iw % fw != 0 || ih % fh != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad sprite frame size");
    }
    frames = (nj_s4)((iw / fw) * (ih / fh));
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    img = nj_root(vm, img);
    nj_field_write_ref(vm, self,
                       siemens_f(vm, NJ_C_SISPRITE, "sourceImage",
                                 "L" NJ_C_IMAGE ";", 0), img);
    sprite_set_int(vm, self, "numberFrames", frames);
    sprite_set_int(vm, self, "srcFrameWidth", fw);
    sprite_set_int(vm, self, "srcFrameHeight", fh);
    sprite_set_int(vm, self, "sequenceIndex", 0);
    layer_set_int(vm, self, "width", fw);
    layer_set_int(vm, self, "height", fh);
    layer_set_int(vm, self, "x", 0);
    layer_set_int(vm, self, "y", 0);
    layer_set_visible(vm, self, 1);
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_sprite_init1)
{
    nj_ref self = NJ_THIS(args), img = NJ_ARG_REF(args, 0);
    int w = 0, h = 0;

    if (!img || !nj_midp_image_size(vm, img, &w, &h)) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    return sprite_init(vm, self, img, w, h);
}

NJFN(siemens_sprite_init3)
{
    return sprite_init(vm, NJ_THIS(args), NJ_ARG_REF(args, 0),
                       NJ_ARG_INT(args, 1), NJ_ARG_INT(args, 2));
}

NJFN(siemens_sprite_set_frame)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 index = NJ_ARG_INT(args, 0);
    nj_s4 n = sprite_get_int(vm, self, "numberFrames");

    if (index < 0 || index >= n) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "sprite frame");
    }
    sprite_set_int(vm, self, "sequenceIndex", index);
    return NJ_OK;
}

NJFN(siemens_sprite_get_frame)
{
    ret->i = sprite_get_int(vm, NJ_THIS(args), "sequenceIndex");
    return NJ_OK;
}

NJFN(siemens_sprite_frame_count)
{
    ret->i = sprite_get_int(vm, NJ_THIS(args), "numberFrames");
    return NJ_OK;
}

NJFN(siemens_sprite_seq_length)
{
    ret->i = sprite_get_int(vm, NJ_THIS(args), "numberFrames");
    return NJ_OK;
}

NJFN(siemens_sprite_next)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 n = sprite_get_int(vm, self, "numberFrames");
    nj_s4 i = sprite_get_int(vm, self, "sequenceIndex");

    if (n > 0) {
        sprite_set_int(vm, self, "sequenceIndex", (i + 1) % n);
    }
    return NJ_OK;
}

NJFN(siemens_sprite_prev)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 n = sprite_get_int(vm, self, "numberFrames");
    nj_s4 i = sprite_get_int(vm, self, "sequenceIndex");

    if (n > 0) {
        sprite_set_int(vm, self, "sequenceIndex", i == 0 ? n - 1 : i - 1);
    }
    return NJ_OK;
}

NJFN(siemens_sprite_paint)
{
    nj_ref self = NJ_THIS(args), g = NJ_ARG_REF(args, 0);
    nj_ref img = sprite_image(vm, self);
    nj_s4 fw = sprite_get_int(vm, self, "srcFrameWidth");
    nj_s4 fh = sprite_get_int(vm, self, "srcFrameHeight");
    nj_s4 n = sprite_get_int(vm, self, "numberFrames");
    nj_s4 idx = sprite_get_int(vm, self, "sequenceIndex");
    nj_s4 x = layer_get_int(vm, self, "x");
    nj_s4 y = layer_get_int(vm, self, "y");
    int iw = 0, ih = 0, cols = 1;
    nj_value a[9];
    nj_u4 mark;

    if (!g) {
        return nj_throw(vm, "java/lang/NullPointerException", "graphics");
    }
    if (!img || !nj_midp_image_size(vm, img, &iw, &ih)) {
        return NJ_OK;
    }
    if (fw < 1 || fh < 1) {
        return NJ_OK;
    }
    if (idx < 0 || idx >= n) {
        idx = 0;
    }
    cols = iw / fw;
    if (cols < 1) {
        cols = 1;
    }
    a[0].r = img;
    a[1].i = (idx % cols) * fw;
    a[2].i = (idx / cols) * fh;
    a[3].i = fw;
    a[4].i = fh;
    a[5].i = 0;                       /* TRANS_NONE */
    a[6].i = x;
    a[7].i = y;
    a[8].i = SIEMENS_ANCHOR_TOP_LEFT;

    mark = nj_root_mark(vm);
    img = nj_root(vm, img);
    g = nj_root(vm, g);
    (void)nj_call(vm, g, NJ_C_GRAPHICS, "drawRegion",
                  "(L" NJ_C_IMAGE ";IIIIIIII)V", a, NULL);
    nj_root_release(vm, mark);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

/* color_game/Sprite collisions and copy/swap helpers. */
static nj_s4 sprite_int(nj_vm *vm, nj_ref self, const char *name)
{
    nj_field *f = siemens_f(vm, NJ_C_SISPRITE, name, "I", 0);
    return f ? nj_iget(vm, self, f) : 0;
}

static void sprite_int_set(nj_vm *vm, nj_ref self, const char *name, nj_s4 v)
{
    nj_field *f = siemens_f(vm, NJ_C_SISPRITE, name, "I", 0);
    if (f) {
        nj_iput(vm, self, f, v);
    }
}

NJFN(siemens_sprite_set_collision)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 w = NJ_ARG_INT(args, 2), h = NJ_ARG_INT(args, 3);

    if (w < 0 || h < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative collision rectangle");
    }
    sprite_int_set(vm, self, "collisionRectX", NJ_ARG_INT(args, 0));
    sprite_int_set(vm, self, "collisionRectY", NJ_ARG_INT(args, 1));
    sprite_int_set(vm, self, "collisionRectWidth", w);
    sprite_int_set(vm, self, "collisionRectHeight", h);
    return NJ_OK;
}

NJFN(siemens_sprite_collides)
{
    nj_ref self = NJ_THIS(args), other = NJ_ARG_REF(args, 0);
    nj_s4 l, t, r, b, ol, ot, orr, ob;

    if (!other) {
        return nj_throw(vm, "java/lang/NullPointerException", "sprite");
    }
    if (!layer_get_int(vm, self, "visible") ||
        !layer_get_int(vm, other, "visible")) {
        ret->i = 0;
        return NJ_OK;
    }
    l = layer_get_int(vm, self, "x") + sprite_int(vm, self, "collisionRectX");
    t = layer_get_int(vm, self, "y") + sprite_int(vm, self, "collisionRectY");
    r = l + sprite_int(vm, self, "collisionRectWidth");
    b = t + sprite_int(vm, self, "collisionRectHeight");
    ol = layer_get_int(vm, other, "x") +
         sprite_int(vm, other, "collisionRectX");
    ot = layer_get_int(vm, other, "y") +
         sprite_int(vm, other, "collisionRectY");
    orr = ol + sprite_int(vm, other, "collisionRectWidth");
    ob = ot + sprite_int(vm, other, "collisionRectHeight");
    (void)NJ_ARG_INT(args, 1);
    ret->i = (l < orr && ol < r && t < ob && ot < b) ? 1 : 0;
    return NJ_OK;
}

NJFN(siemens_sprite_init_copy)
{
    nj_ref self = NJ_THIS(args), other = NJ_ARG_REF(args, 0);
    nj_ref img;
    nj_s4 fw, fh, oldx, oldy;
    nj_u4 mark;

    if (!other) {
        return nj_throw(vm, "java/lang/NullPointerException", "sprite");
    }
    img = sprite_image(vm, other);
    fw = sprite_int(vm, other, "srcFrameWidth");
    fh = sprite_int(vm, other, "srcFrameHeight");
    oldx = layer_get_int(vm, other, "x");
    oldy = layer_get_int(vm, other, "y");
    mark = nj_root_mark(vm);
    other = nj_root(vm, other);
    img = nj_root(vm, img);
    if (sprite_init(vm, self, img, fw, fh) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    layer_set_int(vm, self, "x", oldx);
    layer_set_int(vm, self, "y", oldy);
    sprite_int_set(vm, self, "collisionRectX",
                   sprite_int(vm, other, "collisionRectX"));
    sprite_int_set(vm, self, "collisionRectY",
                   sprite_int(vm, other, "collisionRectY"));
    sprite_int_set(vm, self, "collisionRectWidth",
                   sprite_int(vm, other, "collisionRectWidth"));
    sprite_int_set(vm, self, "collisionRectHeight",
                   sprite_int(vm, other, "collisionRectHeight"));
    layer_set_visible(vm, self, layer_get_int(vm, other, "visible"));
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_sprite_set_image)
{
    nj_ref self = NJ_THIS(args), img = NJ_ARG_REF(args, 0);
    nj_s4 fw = NJ_ARG_INT(args, 1), fh = NJ_ARG_INT(args, 2);
    nj_s4 oldx, oldy;
    nj_u4 mark;

    if (!img) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    oldx = layer_get_int(vm, self, "x");
    oldy = layer_get_int(vm, self, "y");
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    img = nj_root(vm, img);
    if (sprite_init(vm, self, img, fw, fh) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    layer_set_int(vm, self, "x", oldx);
    layer_set_int(vm, self, "y", oldy);
    sprite_int_set(vm, self, "collisionRectX", 0);
    sprite_int_set(vm, self, "collisionRectY", 0);
    sprite_int_set(vm, self, "collisionRectWidth", fw);
    sprite_int_set(vm, self, "collisionRectHeight", fh);
    nj_root_release(vm, mark);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* ExtendedImage                                                       */
/* ------------------------------------------------------------------ */
static nj_ref ximg_image(nj_vm *vm, nj_ref self)
{
    nj_field *f = siemens_f(vm, NJ_C_SIXIMG, "image", "L" NJ_C_IMAGE ";", 0);
    return f ? nj_field_read_ref(vm, self, f) : NULL;
}

NJFN(siemens_ximg_init)
{
    nj_ref self = NJ_THIS(args), img = NJ_ARG_REF(args, 0);
    int w = 0, h = 0, n;
    nj_u4 *src, *dst;
    nj_ref copy = NULL;
    nj_field *f;
    nj_u4 mark;

    if (!img || !nj_midp_image_size(vm, img, &w, &h)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "ExtendedImage needs an image");
    }
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    img = nj_root(vm, img);
    src = nj_midp_image_pixels(vm, img);
    if (src && w > 0 && h > 0) {
        copy = nj_midp_image_new(vm, w, h, 1);
        if (copy) {
            copy = nj_root(vm, copy);
            dst = nj_midp_image_pixels(vm, copy);
            n = w * h;
            if (dst) {
                int k;
                for (k = 0; k < n; k++) {
                    dst[k] = src[k];
                }
            }
        } else {
            nj_clear_exception(vm);
        }
    }
    f = siemens_f(vm, NJ_C_SIXIMG, "image", "L" NJ_C_IMAGE ";", 0);
    if (f) {
        nj_field_write_ref(vm, self, f, copy ? copy : img);
    }
    if (copy && si_image_is_2bpp(vm, img)) {
        si_image_set_2bpp(vm, copy, 1);
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_ximg_get_image)
{
    ret->r = ximg_image(vm, NJ_THIS(args));
    return NJ_OK;
}

/* Fill the wrapped image: 0 is white, anything else black (reference). */
NJFN(siemens_ximg_clear)
{
    nj_ref self = NJ_THIS(args), img = ximg_image(vm, self);
    nj_s4 color = NJ_ARG_INT(args, 0);
    nj_u4 fill;
    nj_u4 *px;
    int w = 0, h = 0, n, k;

    if (!img || !nj_midp_image_size(vm, img, &w, &h)) {
        return NJ_OK;
    }
    if (si_image_is_2bpp(vm, img)) {
        int c = color & 3;
        fill = c == 0 ? 0x00FFFFFFu :
               c == 1 ? 0xFFFFFFFFu : 0xFF000000u;
    } else {
        fill = (color & 1) ? 0xFF000000u : 0xFFFFFFFFu;
    }
    px = nj_midp_image_pixels(vm, img);
    if (!px) {
        return NJ_OK;
    }
    n = w * h;
    for (k = 0; k < n; k++) {
        px[k] = fill;
    }
    return NJ_OK;
}

/* Draw the wrapped image at (x,y) into the current Canvas' backing buffer,
 * which the frame pump presents; fall back to the port screen surface. */
NJFN(siemens_ximg_blit)
{
    nj_ref self = NJ_THIS(args), img = ximg_image(vm, self);
    nj_ref cur, buf = NULL, g;
    nj_s4 x = NJ_ARG_INT(args, 0), y = NJ_ARG_INT(args, 1);
    nj_u4 mark;
    nj_value a[4];
    nj_field *f;

    if (!img) {
        return NJ_OK;
    }
    cur = nj_midp_current(vm);
    if (!cur) {
        return NJ_OK;
    }
    f = siemens_f(vm, NJ_C_CANVAS, "cBuffer", "L" NJ_C_IMAGE ";", 0);
    if (f) {
        buf = nj_field_read_ref(vm, cur, f);
    }
    if (!buf) {
        return NJ_OK;    /* no backing buffer to composite into */
    }
    g = nj_midp_image_graphics(vm, buf);
    if (!g) {
        nj_clear_exception(vm);
        return NJ_OK;
    }
    mark = nj_root_mark(vm);
    img = nj_root(vm, img);
    g = nj_root(vm, g);
    a[0].r = img;
    a[1].i = x;
    a[2].i = y;
    a[3].i = SIEMENS_ANCHOR_TOP_LEFT;
    (void)nj_call(vm, g, NJ_C_GRAPHICS, "drawImage", "(L" NJ_C_IMAGE ";III)V",
                  a, NULL);
    nj_root_release(vm, mark);
    if (nj_has_exception(vm)) {
        nj_clear_exception(vm);
        return NJ_OK;
    }
    nj_midp_repaint(vm);
    return NJ_OK;
}

static int ximg_bounds(nj_vm *vm, nj_ref self, int *w, int *h, nj_u4 **px,
                       nj_u4 *mark_out, int *is2_out)
{
    nj_ref img = ximg_image(vm, self);
    nj_u4 mark = nj_root_mark(vm);
    int ok = 0;
    int is2 = 0;

    img = nj_root(vm, img);
    if (img && nj_midp_image_size(vm, img, w, h)) {
        is2 = si_image_is_2bpp(vm, img);
        *px = nj_midp_image_pixels(vm, img);
        if (*px) {
            ok = 1;
        }
    }
    if (!ok) {
        nj_root_release(vm, mark);
    }
    *mark_out = mark;
    if (is2_out) {
        *is2_out = is2;
    }
    return ok;
}

NJFN(siemens_ximg_get_pixel)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 x = NJ_ARG_INT(args, 0), y = NJ_ARG_INT(args, 1);
    int w = 0, h = 0, is2 = 0;
    nj_u4 *px, mark;
    nj_u4 p;

    if (!ximg_bounds(vm, self, &w, &h, &px, &mark, &is2)) {
        ret->i = 0;
        return NJ_OK;
    }
    if (x < 0 || y < 0 || x >= w || y >= h) {
        nj_root_release(vm, mark);
        ret->i = 0;
        return NJ_OK;
    }
    p = px[y * w + x];
    nj_root_release(vm, mark);
    if (is2) {
        ret->i = (p & 0xFF000000u) == 0 ? 0 :
                 (p & 0xFFFFFFu) == 0xFFFFFFu ? 1 : 2;
    } else {
        ret->i = (p & 0xFFFFFFu) == 0xFFFFFFu ? 0 : 1;
    }
    return NJ_OK;
}

NJFN(siemens_ximg_set_pixel)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 x = NJ_ARG_INT(args, 0), y = NJ_ARG_INT(args, 1);
    nj_s4 v = NJ_ARG_INT(args, 2);
    int w = 0, h = 0, is2 = 0;
    nj_u4 *px, mark;
    nj_u4 p;

    if (!ximg_bounds(vm, self, &w, &h, &px, &mark, &is2)) {
        return NJ_OK;
    }
    if (x < 0 || y < 0 || x >= w || y >= h) {
        nj_root_release(vm, mark);
        return NJ_OK;
    }
    if (is2) {
        int c = v & 3;
        p = c == 0 ? 0x00FFFFFFu :
            c == 1 ? 0xFFFFFFFFu : 0xFF000000u;
    } else {
        p = (v & 1) ? 0xFF000000u : 0xFFFFFFFFu;
    }
    px[y * w + x] = p;
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_ximg_get_pixels)
{
    nj_ref self = NJ_THIS(args), arr = NJ_ARG_REF(args, 0);
    nj_s4 x = NJ_ARG_INT(args, 1), y = NJ_ARG_INT(args, 2);
    nj_s4 bw = NJ_ARG_INT(args, 3), bh = NJ_ARG_INT(args, 4);
    int iw = 0, ih = 0, row, col;
    int is2 = 0;
    nj_u4 *px, mark;
    nj_u1 *out;
    nj_u4 len;

    if (!arr) {
        return nj_throw(vm, "java/lang/NullPointerException", "pixels");
    }
    if (((unsigned)x & 7u) != 0 || ((unsigned)bw & 7u) != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "x and width must be multiples of 8.");
    }
    if (!ximg_bounds(vm, self, &iw, &ih, &px, &mark, &is2)) {
        return NJ_OK;
    }
    len = nj_array_length(arr);
    out = (nj_u1 *)nj_array_data(arr);
    if (bw > 0 && bh > 0) {
        for (row = 0; row < bh; row++) {
            for (col = 0; col < bw; col++) {
                int xx = x + col, yy = y + row;
                nj_u4 p = 0;
                nj_u4 bit_off = (nj_u4)row * (nj_u4)bw + (nj_u4)col;
                nj_u4 byte_idx = is2 ? bit_off / 4u : bit_off / 8u;
                unsigned bit_idx = is2 ? (unsigned)(bit_off & 3u) :
                                        (unsigned)(bit_off & 7u);
                nj_u1 val;
                if (byte_idx >= len) {
                    continue;
                }
                if (xx >= 0 && yy >= 0 && xx < iw && yy < ih) {
                    p = px[yy * iw + xx];
                }
                if (is2) {
                    val = (p & 0xFF000000u) == 0 ? 0u :
                          (p & 0xFFFFFFu) == 0xFFFFFFu ? 1u : 2u;
                    out[byte_idx] = (nj_u1)((out[byte_idx] &
                        (nj_u1)~(3u << (6u - bit_idx * 2u))) |
                        (nj_u1)(val << (6u - bit_idx * 2u)));
                } else {
                    val = (p & 0xFFFFFFu) == 0xFFFFFFu ? 0u : 1u;
                    out[byte_idx] = (nj_u1)((out[byte_idx] &
                        (nj_u1)~(1u << (7u - bit_idx))) |
                        (nj_u1)(val << (7u - bit_idx)));
                }
            }
        }
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_ximg_set_pixels)
{
    nj_ref self = NJ_THIS(args), arr = NJ_ARG_REF(args, 0);
    nj_s4 x = NJ_ARG_INT(args, 1), y = NJ_ARG_INT(args, 2);
    nj_s4 bw = NJ_ARG_INT(args, 3), bh = NJ_ARG_INT(args, 4);
    int iw = 0, ih = 0, row, col;
    int is2 = 0;
    nj_u4 *px, mark;
    nj_u1 *in;
    nj_u4 len;

    if (!arr) {
        return NJ_OK;
    }
    if (((unsigned)x & 7u) != 0 || ((unsigned)bw & 7u) != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "x and width must be multiples of 8.");
    }
    if (!ximg_bounds(vm, self, &iw, &ih, &px, &mark, &is2)) {
        return NJ_OK;
    }
    len = nj_array_length(arr);
    in = (nj_u1 *)nj_array_data(arr);
    if (bw > 0 && bh > 0) {
        int start_x = x < 0 ? 0 : x;
        int start_y = y < 0 ? 0 : y;
        int end_x = x + bw;
        int end_y = y + bh;
        if (end_x > iw) end_x = iw;
        if (end_y > ih) end_y = ih;
        if (end_x < start_x) end_x = start_x;
        if (end_y < start_y) end_y = start_y;
        for (row = start_y; row < end_y; row++) {
            for (col = start_x; col < end_x; col++) {
                int src_x = col - x, src_y = row - y;
                nj_u4 bit_off = (nj_u4)src_y * (nj_u4)bw +
                                (nj_u4)src_x;
                nj_u4 byte_idx = is2 ? bit_off / 4u : bit_off / 8u;
                unsigned bit_idx = is2 ? (unsigned)(bit_off & 3u) :
                                        (unsigned)(bit_off & 7u);
                nj_u4 val;
                nj_u4 p;
                if (byte_idx >= len) {
                    continue;
                }
                if (is2) {
                    val = (in[byte_idx] >> (6u - bit_idx * 2u)) & 3u;
                    p = val == 0 ? 0x00FFFFFFu :
                        val == 1 ? 0xFFFFFFFFu : 0xFF000000u;
                } else {
                    val = (in[byte_idx] >> (7u - bit_idx)) & 1u;
                    p = val ? 0xFF000000u : 0xFFFFFFFFu;
                }
                px[row * iw + col] = p;
            }
        }
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Light: the screen backlight cannot be controlled from here.          */
/* ------------------------------------------------------------------ */
NJFN(siemens_light_on)  { (void)args; (void)ret; return NJ_OK; }
NJFN(siemens_light_off) { (void)args; (void)ret; return NJ_OK; }

/* ------------------------------------------------------------------ */
/* The wider Siemens games/IO/media surface                          */
/* ------------------------------------------------------------------ */
/* These are the classes real Siemens SDK titles still ask for.  The
 * original module only declared the handful the first three corpus titles
 * touched; every other title failed at class load.  Keep the additions
 * deliberately additive and use the same reference behaviour as the rest of
 * this file. */
#define NJ_C_SIVIB     "com/siemens/mp/game/Vibrator"
#define NJ_C_SIMELODY  "com/siemens/mp/game/Melody"
#define NJ_C_SIMCOMP   "com/siemens/mp/game/MelodyComposer"
#define NJ_C_SIGOBJ    "com/siemens/mp/game/GraphicObject"
#define NJ_C_SIGOMGR   "com/siemens/mp/game/GraphicObjectManager"
#define NJ_C_SISPRITE2 "com/siemens/mp/game/Sprite"
#define NJ_C_SISOUND   "com/siemens/mp/game/Sound"
#define NJ_C_SITBG     "com/siemens/mp/game/TiledBackground"
#define NJ_C_SIUI      "com/siemens/mp/ui/Image"
#define NJ_C_SIFILE    "com/siemens/mp/io/File"
#define NJ_C_SISMSCONN "com/siemens/mp/io/Connection"
#define NJ_C_SISMSLISTEN "com/siemens/mp/io/ConnectionListener"
#define NJ_C_SISMS     "com/siemens/mp/gsm/SMS"
#define NJ_C_SICGC     "com/siemens/mp/color_game/GameCanvas"
#define NJ_C_SITLAYER  "com/siemens/mp/color_game/TiledLayer"
#define NJ_C_SIMGR     "com/siemens/mp/media/Manager"
#define NJ_C_SIPLAYER  "com/siemens/mp/media/Player"
#define NJ_C_SICONTROLABLE "com/siemens/mp/media/Controllable"
#define NJ_C_SICONTROL "com/siemens/mp/media/Control"
#define NJ_C_SIPLISTEN "com/siemens/mp/media/PlayerListener"
#define NJ_C_SIMEXC    "com/siemens/mp/media/MediaException"
#define NJ_C_SINOTALLOW "com/siemens/mp/NotAllowedException"
#define NJ_C_SIVOL     "com/siemens/mp/media/control/VolumeControl"
#define NJ_C_SIDEBUG   "com/siemens/mp/misc/Debug"
#define NJ_C_SINMEM    "com/siemens/mp/misc/NativeMem"
#define NJ_C_SISTRCONV "com/siemens/mp/misc/StringConverter"
#define NJ_C_SIGC_BASE "javax/microedition/lcdui/game/GameCanvas"
#define NJ_C_SIPCONT   "com/siemens/mp/media/Controllable"
#define NJ_C_SIPCTRL   "com/siemens/mp/media/Control"
#define NJ_C_SIPVOL    "com/siemens/mp/media/control/VolumeControl"
#define NJ_C_SIPUSH    "javax/microedition/io/PushRegistry"
#define NJ_C_SIVODSND  "com/vodafone/v10/sound/Sound"
#define NJ_C_SIVODSPL  "com/vodafone/v10/sound/SoundPlayer"
#define NJ_C_SIVODTRK  "com/vodafone/v10/sound/SoundTrack"
#define NJ_C_SIVODDC   "com/vodafone/v10/system/device/DeviceControl"
#define NJ_C_SIVODML   "com/vodafone/v10/system/device/MailListener"
#define NJ_C_SIVODRSL  "com/vodafone/v10/system/device/RingStateListener"
#define NJ_C_SIVODSAL  "com/vodafone/v10/system/device/ScheduledAlarmListener"
#define NJ_C_SIVODTL   "com/vodafone/v10/system/device/TelephonyListener"
#define NJ_C_SIMOTVIB  "com/mot/iden/multimedia/Vibrator"
#define NJ_C_SISAMAUD  "com/samsung/util/AudioClip"
#define NJ_C_JPLAYER   "javax/microedition/media/Player"
#define NJ_C_JMANAGER  "javax/microedition/media/Manager"
#define NJ_C_JPCTRL    "javax/microedition/media/Control"
#define NJ_C_BAIS      "java/io/ByteArrayInputStream"

#define SIEMENS_F(vm, cls, name, desc) \
    nj_field_lookup((vm), (cls), (name), (desc), 0)

static nj_s4 si_int(nj_vm *vm, nj_ref o, const char *cls, const char *name)
{
    nj_field *f = SIEMENS_F(vm, cls, name, "I");
    return f ? nj_iget(vm, o, f) : 0;
}

static void si_set_int(nj_vm *vm, nj_ref o, const char *cls,
                       const char *name, nj_s4 v)
{
    nj_field *f = SIEMENS_F(vm, cls, name, "I");
    if (f) {
        nj_iput(vm, o, f, v);
    }
}

static nj_ref si_ref(nj_vm *vm, nj_ref o, const char *cls,
                     const char *name, const char *desc)
{
    nj_field *f = SIEMENS_F(vm, cls, name, desc);
    return f ? nj_field_read_ref(vm, o, f) : NULL;
}

static void si_set_ref(nj_vm *vm, nj_ref o, const char *cls,
                       const char *name, const char *desc, nj_ref v)
{
    nj_field *f = SIEMENS_F(vm, cls, name, desc);
    if (f) {
        nj_field_write_ref(vm, o, f, v);
    }
}

static nj_status si_throw(nj_vm *vm, const char *cls, const char *msg)
{
    return nj_throw(vm, cls, msg);
}

/* Build an ARGB8888 Image from the three Siemens packed bitmap formats.
 * mode 0: 1bpp opaque (0=white, 1=black), mode 1: 2bpp transparent
 * (0=transparent, 1=white, 2/3=black), mode 2: 3-2-3 RGB with 0xC0 as the
 * transparent escape.  The caller owns the returned rooted reference. */
static nj_ref si_image_bitmap(nj_vm *vm, nj_ref data, int w, int h, int mode)
{
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img = NULL;
    nj_u4 *px;
    const nj_u1 *b;
    nj_u4 len, need;
    int n, i;

    if (!data) {
        (void)si_throw(vm, "java/lang/NullPointerException", "image data");
        nj_root_release(vm, mark);
        return NULL;
    }
    if (w <= 0 || h <= 0) {
        (void)si_throw(vm, "java/lang/IllegalArgumentException",
                       "image dimensions must be positive");
        nj_root_release(vm, mark);
        return NULL;
    }
    len = nj_array_length(data);
    n = w * h;
    if (mode == 0) {
        need = ((nj_u4)n + 7u) / 8u;
    } else if (mode == 1) {
        need = ((nj_u4)n * 2u + 7u) / 8u;
    } else {
        need = (nj_u4)n;
    }
    if (len < need) {
        (void)si_throw(vm, "java/lang/ArrayIndexOutOfBoundsException",
                       "image data is too short");
        nj_root_release(vm, mark);
        return NULL;
    }
    img = nj_root(vm, nj_midp_image_new(vm, w, h, 1));
    if (!img) {
        nj_root_release(vm, mark);
        return NULL;
    }
    px = nj_midp_image_pixels(vm, img);
    if (!px) {
        nj_root_release(vm, mark);
        return NULL;
    }
    b = (const nj_u1 *)nj_array_data(data);
    for (i = 0; i < n; i++) {
        nj_u4 p = 0xFFFFFFFFu;
        if (mode == 0) {
            nj_u1 bit = (nj_u1)((b[i >> 3] >> (7 - (i & 7))) & 1u);
            p = bit ? 0xFF000000u : 0xFFFFFFFFu;
        } else if (mode == 1) {
            unsigned shift = 6u - (unsigned)((i & 3) * 2);
            nj_u1 v = (nj_u1)((b[i >> 2] >> shift) & 3u);
            p = v == 0 ? 0x00FFFFFFu :
                v == 1 ? 0xFFFFFFFFu : 0xFF000000u;
        } else {
            nj_u1 v = b[i];
            if ((nj_u1)v == (nj_u1)0xC0u) {
                p = 0x00000000u;
            } else {
                int red = (v >> 5) & 7;
                int green = (v >> 2) & 7;
                int blue = v & 3;
                red = (red * 255) / 7;
                green = (green * 255) / 7;
                blue = (blue * 255) / 3;
                p = 0xFF000000u | ((nj_u4)red << 16) |
                    ((nj_u4)green << 8) | (nj_u4)blue;
            }
        }
        px[i] = p;
    }
    nj_root_release(vm, mark);
    return img;
}

static nj_ref si_image_copy_region(nj_vm *vm, nj_ref src, int sx, int sy,
                                   int w, int h, nj_ref mask, int mx, int my)
{
    nj_ref out;
    nj_u4 *dst, *sp, *mp = NULL;
    int row, col, sw = 0, sh = 0;

    if (!src || !nj_midp_image_size(vm, src, &sw, &sh) || w <= 0 || h <= 0) {
        return NULL;
    }
    out = nj_midp_image_new(vm, w, h, 1);
    if (!out) {
        return NULL;
    }
    dst = nj_midp_image_pixels(vm, out);
    sp = nj_midp_image_pixels(vm, src);
    if (mask) {
        mp = nj_midp_image_pixels(vm, mask);
    }
    if (!dst || !sp) {
        return out;
    }
    for (row = 0; row < h; row++) {
        for (col = 0; col < w; col++) {
            int x = sx + col, y = sy + row;
            nj_u4 p = 0x00000000u;
            if (x >= 0 && y >= 0 && x < sw && y < sh) {
                p = sp[y * sw + x];
            }
            if (mask && mp) {
                int xx = mx + col, yy = my + row;
                if (xx >= 0 && yy >= 0 && xx < sw && yy < sh &&
                    mp[yy * sw + xx] == 0xFFFFFFFFu) {
                    p = 0x00000000u;
                }
            }
            dst[row * w + col] = p;
        }
    }
    return out;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.Vibrator                                        */
/* ------------------------------------------------------------------ */
NJFN(siemens_vibrator_init) { (void)args; (void)ret; return NJ_OK; }

NJFN(siemens_vibrator_trigger)
{
    int ms = (int)NJ_ARG_INT(args, 0);
    if (ms < 0) ms = 0;
    if (vm->port && vm->port->vibrate) {
        vm->port->vibrate(vm->port->ud, ms);
    }
    return NJ_OK;
}

NJFN(siemens_vibrator_start)
{
    if (vm->port && vm->port->vibrate) {
        vm->port->vibrate(vm->port->ud, 1000000);
    }
    return NJ_OK;
}

NJFN(siemens_vibrator_stop)
{
    if (vm->port && vm->port->vibrate) {
        vm->port->vibrate(vm->port->ud, 0);
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.Sound                                           */
/* ------------------------------------------------------------------ */
NJFN(siemens_sound_init) { (void)args; (void)ret; return NJ_OK; }

NJFN(siemens_sound_play_tone)
{
    nj_s4 freq = NJ_ARG_INT(args, 0);
    nj_s4 time = NJ_ARG_INT(args, 1);
    int note;
    nj_value a[3];

    if (freq < 1) {
        note = 0;
    } else {
        double d = log((double)freq / 8.176) * 17.31234049066755;
        note = (int)(d >= 0.0 ? d + 0.5 : d - 0.5);
    }
    a[0].i = note;
    a[1].i = time;
    a[2].i = 100;
    if (nj_call_static(vm, NJ_C_JMANAGER, "playTone", "(III)V", a, NULL)
        != NJ_OK) {
        nj_clear_exception(vm);
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.Melody / MelodyComposer                         */
/* ------------------------------------------------------------------ */
static void si_melody_clear_exc(nj_vm *vm)
{
    if (nj_has_exception(vm)) {
        nj_clear_exception(vm);
    }
}

static nj_status si_melody_open_player(nj_vm *vm, nj_ref self)
{
    nj_ref data = si_ref(vm, self, NJ_C_SIMELODY, "data", "[B");
    nj_ref player = NULL;
    nj_u4 mark;
    nj_value a[3];

    if (!data) {
        return NJ_OK;
    }
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    data = nj_root(vm, data);
    {
        nj_ref bais = nj_root(vm, nj_object_new(vm, NJ_C_BAIS));
        if (bais) {
            a[0].r = data;
            if (nj_call_special(vm, bais, NJ_C_BAIS, "<init>", "([B)V",
                                a, NULL) == NJ_OK) {
                nj_value rv;
                a[0].r = bais;
                a[1].r = nj_string_new(vm, "audio/x-mid");
                if (a[1].r) {
                    rv.i = 0;
                    if (nj_call_static(vm, NJ_C_JMANAGER, "createPlayer",
                                       "(Ljava/io/InputStream;Ljava/lang/String;)L"
                                       NJ_C_JPLAYER ";",
                                       a, &rv) == NJ_OK && rv.r) {
                        player = rv.r;
                        player = nj_root(vm, player);
                        (void)nj_call(vm, player, NJ_C_JPLAYER, "prefetch",
                                      "()V", NULL, NULL);
                        si_melody_clear_exc(vm);
                        si_set_ref(vm, self, NJ_C_SIMELODY, "player",
                                   "L" NJ_C_JPLAYER ";", player);
                    }
                }
                si_melody_clear_exc(vm);
            }
        }
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_melody_init)
{
    nj_ref self = NJ_THIS(args);
    si_set_ref(vm, self, NJ_C_SIMELODY, "data", "[B", NULL);
    si_set_ref(vm, self, NJ_C_SIMELODY, "player", "L" NJ_C_JPLAYER ";", NULL);
    return NJ_OK;
}

NJFN(siemens_melody_init_data)
{
    nj_ref self = NJ_THIS(args), data = NJ_ARG_REF(args, 0);

    if (!self) {
        return NJ_ERR;
    }
    si_set_ref(vm, self, NJ_C_SIMELODY, "data", "[B", data);
    si_set_ref(vm, self, NJ_C_SIMELODY, "player", "L" NJ_C_JPLAYER ";", NULL);
    return si_melody_open_player(vm, self);
}

NJFN(siemens_melody_play)
{
    nj_ref self = NJ_THIS(args);
    nj_ref player = si_ref(vm, self, NJ_C_SIMELODY, "player",
                           "L" NJ_C_JPLAYER ";");
    if (!player) {
        if (si_melody_open_player(vm, self) != NJ_OK) {
            return NJ_ERR;
        }
        player = si_ref(vm, self, NJ_C_SIMELODY, "player",
                        "L" NJ_C_JPLAYER ";");
    }
    if (player) {
        nj_field *f;
        if (nj_call(vm, player, NJ_C_JPLAYER, "start", "()V", NULL, NULL)
            != NJ_OK) {
            si_melody_clear_exc(vm);
        }
        f = nj_field_lookup(vm, NJ_C_SIMELODY, "current",
                            "L" NJ_C_JPLAYER ";", 1);
        if (f) {
            nj_field_write_ref(vm, NULL, f, player);
        }
    }
    return NJ_OK;
}

NJFN(siemens_melody_stop)
{
    nj_field *f = nj_field_lookup(vm, NJ_C_SIMELODY, "current",
                                  "L" NJ_C_JPLAYER ";", 1);
    nj_ref p = f ? nj_field_read_ref(vm, NULL, f) : NULL;
    if (p) {
        if (nj_call(vm, p, NJ_C_JPLAYER, "stop", "()V", NULL, NULL) != NJ_OK) {
            si_melody_clear_exc(vm);
        }
        nj_field_write_ref(vm, NULL, f, NULL);
    }
    return NJ_OK;
}

static int si_ticks_for_length(int len)
{
    switch (len) {
    case 0: return 96;
    case 1: return 48;
    case 2: return 24;
    case 3: return 12;
    case 4: return 6;
    case 5: return 3;
    case 6: return 2;
    case 7: return 144;
    case 8: return 72;
    case 9: return 36;
    case 10: return 18;
    case 11: return 9;
    case 12: return 4;
    case 13: return 3;
    default: return 24;
    }
}

NJFN(siemens_melodycomposer_init)
{
    nj_ref self = NJ_THIS(args);
    si_set_int(vm, self, NJ_C_SIMCOMP, "bpm", 60);
    si_set_int(vm, self, NJ_C_SIMCOMP, "len", 0);
    si_set_int(vm, self, NJ_C_SIMCOMP, "count", 0);
    si_set_int(vm, self, NJ_C_SIMCOMP, "curTick", 0);
    si_set_ref(vm, self, NJ_C_SIMCOMP, "song", "L" NJ_C_SIMELODY ";", NULL);
    return NJ_OK;
}

NJFN(siemens_melodycomposer_bpm)
{
    si_set_int(vm, NJ_THIS(args), NJ_C_SIMCOMP, "bpm", NJ_ARG_INT(args, 0));
    return NJ_OK;
}

NJFN(siemens_melodycomposer_reset)
{
    nj_ref self = NJ_THIS(args);
    si_set_int(vm, self, NJ_C_SIMCOMP, "bpm", 60);
    si_set_int(vm, self, NJ_C_SIMCOMP, "len", 0);
    si_set_int(vm, self, NJ_C_SIMCOMP, "count", 0);
    si_set_int(vm, self, NJ_C_SIMCOMP, "curTick", 0);
    return NJ_OK;
}

NJFN(siemens_melodycomposer_append)
{
    nj_ref self = NJ_THIS(args);
    nj_ref notes, ticks;
    int note = (int)NJ_ARG_INT(args, 0);
    int length = (int)NJ_ARG_INT(args, 1);
    int count = (int)si_int(vm, self, NJ_C_SIMCOMP, "count");
    int cur = (int)si_int(vm, self, NJ_C_SIMCOMP, "curTick");
    int ticks_len;
    nj_u4 mark;

    if (note == 58 || note == 59) {
        si_set_int(vm, self, NJ_C_SIMCOMP, "curTick",
                   cur + si_ticks_for_length(length));
        return NJ_OK;
    }
    if (note == 60 || note == 61 || note == 62 || note == 63 ||
        note == 64 || note == 65 || note == 66 || note == 67) {
        return NJ_OK;
    }
    if (count < 0) count = 0;
    if (count >= 2048) {
        return NJ_OK;
    }
    notes = si_ref(vm, self, NJ_C_SIMCOMP, "notes", "[I");
    ticks = si_ref(vm, self, NJ_C_SIMCOMP, "ticks", "[I");
    ticks_len = notes ? (int)nj_array_length(notes) : 0;
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    notes = nj_root(vm, notes);
    ticks = nj_root(vm, ticks);
    if (count >= ticks_len) {
        int newlen = ticks_len ? ticks_len * 2 : 32;
        nj_ref nn = nj_root(vm, nj_array_new(vm, "I", (nj_u4)newlen));
        nj_ref nt = nj_root(vm, nj_array_new(vm, "I", (nj_u4)newlen));
        int k;
        if (!nn || !nt) {
            nj_root_release(vm, mark);
            return NJ_ERR;
        }
        for (k = 0; k < count; k++) {
            nj_array_set_int(nn, (nj_u4)k, nj_array_get_int(notes, (nj_u4)k));
            nj_array_set_int(nt, (nj_u4)k, nj_array_get_int(ticks, (nj_u4)k));
        }
        notes = nn;
        ticks = nt;
        si_set_ref(vm, self, NJ_C_SIMCOMP, "notes", "[I", notes);
        si_set_ref(vm, self, NJ_C_SIMCOMP, "ticks", "[I", ticks);
    }
    {
        int midi = (note >= 0 && note < 58) ? note + 24 : 0;
        int t = si_ticks_for_length(length);
        nj_array_set_int(notes, (nj_u4)count, midi);
        nj_array_set_int(ticks, (nj_u4)count, t);
        si_set_int(vm, self, NJ_C_SIMCOMP, "count", count + 1);
        si_set_int(vm, self, NJ_C_SIMCOMP, "len",
                   (int)si_int(vm, self, NJ_C_SIMCOMP, "len") + 1);
        si_set_int(vm, self, NJ_C_SIMCOMP, "curTick", cur + t);
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

static void si_put_var(nj_u1 *buf, int *pos, nj_u4 v)
{
    nj_u1 tmp[5];
    int n = 0;
    tmp[n++] = (nj_u1)(v & 0x7Fu);
    v >>= 7;
    while (v) {
        tmp[n++] = (nj_u1)((v & 0x7Fu) | 0x80u);
        v >>= 7;
    }
    while (n > 0) {
        buf[(*pos)++] = tmp[--n];
    }
}

static int si_build_midi(nj_ref notes, nj_ref ticks, int count, int bpm,
                         nj_u1 *out, int cap)
{
    int pos = 0, i, tlen_pos, len;
    nj_u4 tempo;
    int tick = 0;

    if (cap < 32) return 0;
    out[pos++] = 'M'; out[pos++] = 'T'; out[pos++] = 'h'; out[pos++] = 'd';
    out[pos++] = 0; out[pos++] = 0; out[pos++] = 0; out[pos++] = 6;
    out[pos++] = 0; out[pos++] = 0; out[pos++] = 0; out[pos++] = 1;
    out[pos++] = 0; out[pos++] = 24;
    out[pos++] = 'M'; out[pos++] = 'T'; out[pos++] = 'r'; out[pos++] = 'k';
    tlen_pos = pos;
    pos += 4;
    /* tempo */
    tempo = bpm > 0 ? (nj_u4)(60000000 / bpm) : 1000000u;
    out[pos++] = 0; out[pos++] = 0xFF; out[pos++] = 0x51; out[pos++] = 3;
    out[pos++] = (nj_u1)((tempo >> 16) & 0xFF);
    out[pos++] = (nj_u1)((tempo >> 8) & 0xFF);
    out[pos++] = (nj_u1)(tempo & 0xFF);
    /* square-wave lead */
    out[pos++] = 0; out[pos++] = 0xB0; out[pos++] = 0; out[pos++] = 1;
    out[pos++] = 0; out[pos++] = 0xB0; out[pos++] = 32; out[pos++] = 0;
    out[pos++] = 0; out[pos++] = 0xC0; out[pos++] = 80;
    for (i = 0; i < count && pos + 20 < cap; i++) {
        int n = (int)nj_array_get_int(notes, (nj_u4)i);
        int t = (int)nj_array_get_int(ticks, (nj_u4)i);
        if (n < 0) n = 0;
        if (n > 127) n = 127;
        if (t < 1) t = 1;
        out[pos++] = 0; out[pos++] = 0x90; out[pos++] = (nj_u1)n;
        out[pos++] = 93;
        si_put_var(out, &pos, (nj_u4)t);
        out[pos++] = 0x80; out[pos++] = (nj_u1)n; out[pos++] = 0;
        tick += t;
        (void)tick;
    }
    out[pos++] = 0; out[pos++] = 0xFF; out[pos++] = 0x2F; out[pos++] = 0;
    len = pos - tlen_pos - 4;
    out[tlen_pos] = (nj_u1)((len >> 24) & 0xFF);
    out[tlen_pos + 1] = (nj_u1)((len >> 16) & 0xFF);
    out[tlen_pos + 2] = (nj_u1)((len >> 8) & 0xFF);
    out[tlen_pos + 3] = (nj_u1)(len & 0xFF);
    return pos;
}

NJFN(siemens_melodycomposer_get)
{
    nj_ref self = NJ_THIS(args);
    nj_ref notes = si_ref(vm, self, NJ_C_SIMCOMP, "notes", "[I");
    nj_ref ticks = si_ref(vm, self, NJ_C_SIMCOMP, "ticks", "[I");
    int count = (int)si_int(vm, self, NJ_C_SIMCOMP, "count");
    int bpm = (int)si_int(vm, self, NJ_C_SIMCOMP, "bpm");
    nj_u1 buf[8192];
    int n;
    nj_ref data, melody;
    nj_u4 mark;
    nj_value a[2];

    if (count < 0) count = 0;
    n = si_build_midi(notes, ticks, count, bpm, buf, (int)sizeof(buf));
    if (n <= 0) n = 0;
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    data = nj_root(vm, nj_byte_array_new(vm, (nj_u4)n));
    if (!data) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    if (n > 0) {
        memcpy(nj_array_data(data), buf, (size_t)n);
    }
    melody = nj_root(vm, nj_object_new(vm, NJ_C_SIMELODY));
    if (!melody) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    a[0].r = data;
    if (nj_call_special(vm, melody, NJ_C_SIMELODY, "<init>", "([B)V",
                        a, NULL) != NJ_OK) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    si_set_ref(vm, self, NJ_C_SIMCOMP, "song", "L" NJ_C_SIMELODY ";", melody);
    ret->r = melody;
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_melodycomposer_max)
{
    ret->i = 32767;
    return NJ_OK;
}

NJFN(siemens_melodycomposer_length)
{
    ret->i = (int)si_int(vm, NJ_THIS(args), NJ_C_SIMCOMP, "len");
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Shared helpers for the graph/game classes                           */
/* ------------------------------------------------------------------ */
static nj_s4 si_get_bool(nj_vm *vm, nj_ref o, const char *cls,
                         const char *name)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "Z", 0);
    return f ? nj_iget(vm, o, f) : 0;
}

static void si_set_bool(nj_vm *vm, nj_ref o, const char *cls,
                        const char *name, int v)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "Z", 0);
    if (f) {
        nj_iput(vm, o, f, v ? 1 : 0);
    }
}

static nj_ref si_array_arg(nj_vm *vm, nj_ref a, nj_u4 *len)
{
    if (!a) {
        (void)nj_throw(vm, "java/lang/NullPointerException", "byte array");
        return NULL;
    }
    if (len) *len = nj_array_length(a);
    return a;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.GraphicObject                                  */
/* ------------------------------------------------------------------ */
NJFN(siemens_gobj_init)
{
    (void)args;
    si_set_bool(vm, NJ_THIS(args), NJ_C_SIGOBJ, "visible", 1);
    return NJ_OK;
}

NJFN(siemens_gobj_set_visible)
{
    si_set_bool(vm, NJ_THIS(args), NJ_C_SIGOBJ, "visible",
                NJ_ARG_INT(args, 0) != 0);
    return NJ_OK;
}

NJFN(siemens_gobj_get_visible)
{
    ret->i = si_get_bool(vm, NJ_THIS(args), NJ_C_SIGOBJ, "visible") ? 1 : 0;
    return NJ_OK;
}

NJFN(siemens_gobj_paint)
{
    (void)args;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.GraphicObjectManager                           */
/* ------------------------------------------------------------------ */
static nj_ref gom_vec(nj_vm *vm, nj_ref self, int create)
{
    nj_ref v = si_ref(vm, self, NJ_C_SIGOMGR, "objects", "L" NJ_C_VECTOR ";");
    if (!v && create) {
        nj_u4 mark = nj_root_mark(vm);
        self = nj_root(vm, self);
        v = siemens_vector_new(vm);
        if (v) {
            v = nj_root(vm, v);
            si_set_ref(vm, self, NJ_C_SIGOMGR, "objects",
                       "L" NJ_C_VECTOR ";", v);
        }
        nj_root_release(vm, mark);
    }
    return v;
}

NJFN(siemens_gom_init)
{
    nj_ref self = NJ_THIS(args);
    nj_ref v;
    nj_u4 mark = nj_root_mark(vm);

    self = nj_root(vm, self);
    v = siemens_vector_new(vm);
    if (!v) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    si_set_ref(vm, self, NJ_C_SIGOMGR, "objects", "L" NJ_C_VECTOR ";", v);
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_gom_add)
{
    nj_ref self = NJ_THIS(args), obj = NJ_ARG_REF(args, 0);
    nj_ref v = gom_vec(vm, self, 1);
    nj_value a[1];

    if (!v) return NJ_ERR;
    a[0].r = obj;
    (void)nj_call(vm, v, NJ_C_VECTOR, "addElement",
                  "(Ljava/lang/Object;)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_insert)
{
    nj_ref self = NJ_THIS(args), obj = NJ_ARG_REF(args, 0);
    nj_ref v = gom_vec(vm, self, 1);
    nj_value a[2];

    if (!v) return NJ_ERR;
    a[0].r = obj;
    a[1].i = NJ_ARG_INT(args, 1);
    (void)nj_call(vm, v, NJ_C_VECTOR, "insertElementAt",
                  "(Ljava/lang/Object;I)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_delete_obj)
{
    nj_ref self = NJ_THIS(args), obj = NJ_ARG_REF(args, 0);
    nj_ref v = gom_vec(vm, self, 0);
    nj_value a[1];
    nj_s4 idx;

    if (!v || !obj) return NJ_OK;
    a[0].r = obj;
    idx = nj_call_int(vm, v, NJ_C_VECTOR, "indexOf",
                      "(Ljava/lang/Object;)I", a);
    if (nj_has_exception(vm)) return NJ_ERR;
    if (idx >= 0) {
        a[0].i = idx;
        (void)nj_call(vm, v, NJ_C_VECTOR, "removeElementAt", "(I)V", a, NULL);
    }
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_delete_at)
{
    nj_ref self = NJ_THIS(args);
    nj_ref v = gom_vec(vm, self, 0);
    nj_value a[1];

    if (!v) return NJ_OK;
    a[0].i = NJ_ARG_INT(args, 0);
    (void)nj_call(vm, v, NJ_C_VECTOR, "removeElementAt", "(I)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_get_at)
{
    nj_ref self = NJ_THIS(args);
    nj_ref v = gom_vec(vm, self, 0);
    nj_value a[1];
    nj_value out;

    if (!v) return NJ_OK;
    a[0].i = NJ_ARG_INT(args, 0);
    memset(&out, 0, sizeof(out));
    (void)nj_call(vm, v, NJ_C_VECTOR, "elementAt",
                  "(I)Ljava/lang/Object;", a, &out);
    ret->r = out.r;
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_position)
{
    nj_ref self = NJ_THIS(args);
    nj_ref v = gom_vec(vm, self, 0);
    nj_value a[1];

    if (!v) { ret->i = -1; return NJ_OK; }
    a[0].r = NJ_ARG_REF(args, 0);
    ret->i = nj_call_int(vm, v, NJ_C_VECTOR, "indexOf",
                         "(Ljava/lang/Object;)I", a);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_paint_ext)
{
    nj_ref self = NJ_THIS(args);
    nj_ref ext = NJ_ARG_REF(args, 0);
    nj_ref img = ext ? si_ref(vm, ext, NJ_C_SIXIMG, "image",
                              "L" NJ_C_IMAGE ";") : NULL;
    nj_value a[3];

    if (!img) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    a[0].r = img;
    a[1].i = NJ_ARG_INT(args, 1);
    a[2].i = NJ_ARG_INT(args, 2);
    (void)nj_call(vm, self, NJ_C_SIGOMGR, "paint",
                  "(L" NJ_C_IMAGE ";II)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_gom_paint)
{
    nj_ref self = NJ_THIS(args);
    nj_ref img = NJ_ARG_REF(args, 0);
    nj_ref v = gom_vec(vm, self, 0);
    nj_ref g;
    nj_s4 n, i;
    nj_u4 mark;
    nj_value a[3];

    if (!img) {
        return nj_throw(vm, "java/lang/NullPointerException", "image");
    }
    g = nj_midp_image_graphics(vm, img);
    if (!g) return NJ_ERR;
    if (!v) return NJ_OK;
    n = nj_call_int(vm, v, NJ_C_VECTOR, "size", "()I", NULL);
    if (nj_has_exception(vm)) return NJ_ERR;
    mark = nj_root_mark(vm);
    g = nj_root(vm, g);
    self = nj_root(vm, self);
    v = nj_root(vm, v);
    for (i = 0; i < n; i++) {
        nj_ref obj;
        nj_value ai[1];
        nj_value out;
        ai[0].i = i;
        memset(&out, 0, sizeof(out));
        (void)nj_call(vm, v, NJ_C_VECTOR, "elementAt",
                      "(I)Ljava/lang/Object;", ai, &out);
        if (nj_has_exception(vm)) {
            nj_root_release(vm, mark);
            return NJ_ERR;
        }
        obj = nj_root(vm, out.r);
        if (obj && si_get_bool(vm, obj, NJ_C_SIGOBJ, "visible")) {
            a[0].r = g;
            a[1].i = NJ_ARG_INT(args, 1);
            a[2].i = NJ_ARG_INT(args, 2);
            if (nj_call(vm, obj, NJ_C_SIGOBJ, "paint",
                        "(L" NJ_C_GRAPHICS ";II)V", a, NULL) != NJ_OK) {
                nj_root_release(vm, mark);
                return NJ_ERR;
            }
        }
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_gom_texture_bits)
{
    nj_s4 w = NJ_ARG_INT(args, 0), h = NJ_ARG_INT(args, 1);
    nj_ref data = NJ_ARG_REF(args, 2);
    nj_u4 len, outn, i;
    nj_ref out;
    nj_u1 *dst;
    const nj_u1 *src;

    if (w <= 0 || h <= 0 || (unsigned long long)w * (unsigned long long)h > 0x7FFFFFFFULL) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "bad size");
    }
    if (si_array_arg(vm, data, &len) == NULL) return NJ_ERR;
    if (len < (nj_u4)(w * h)) {
        return nj_throw(vm, "java/lang/ArrayIndexOutOfBoundsException",
                        "texture too short");
    }
    outn = ((nj_u4)w * (nj_u4)h + 7u) / 8u;
    out = nj_byte_array_new(vm, outn);
    if (!out) return NJ_ERR;
    dst = (nj_u1 *)nj_array_data(out);
    src = (const nj_u1 *)nj_array_data(data);
    memset(dst, 0, outn);
    for (i = 0; i < (nj_u4)w * (nj_u4)h; i++) {
        if (src[i] != 0) {
            dst[i >> 3] |= (nj_u1)(1u << (7 - (i & 7)));
        }
    }
    ret->r = out;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.Sprite                                          */
/* ------------------------------------------------------------------ */
static nj_s4 gam_sprite_int(nj_vm *vm, nj_ref self, const char *name)
{
    return si_int(vm, self, NJ_C_SISPRITE2, name);
}

static void gam_sprite_set_int(nj_vm *vm, nj_ref self, const char *name,
                               nj_s4 v)
{
    si_set_int(vm, self, NJ_C_SISPRITE2, name, v);
}

static nj_status gam_sprite_install(nj_vm *vm, nj_ref self, nj_ref full,
                                    nj_ref mask, nj_s4 nf)
{
    int w = 0, h = 0, mw = 0, mh = 0, fh, i;
    nj_ref frames;
    nj_u4 mark;

    if (!full) {
        return nj_throw(vm, "java/lang/NullPointerException", "pixels");
    }
    if (!nj_midp_image_size(vm, full, &w, &h) || nf < 1 ||
        w <= 0 || h <= 0 || (w & 7) != 0 || h % nf != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad sprite shape or frame count");
    }
    if (mask && (!nj_midp_image_size(vm, mask, &mw, &mh) ||
                 mw != w || mh != h)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "mask must have the same size as the sprite");
    }
    fh = h / nf;
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    full = nj_root(vm, full);
    mask = mask ? nj_root(vm, mask) : NULL;
    frames = nj_root(vm, nj_object_array_new(vm, NJ_C_IMAGE, (nj_u4)nf));
    if (!frames) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    for (i = 0; i < nf; i++) {
        nj_ref img = si_image_copy_region(vm, full, 0, i * fh, w, fh,
                                          mask, 0, i * fh);
        if (!img) {
            nj_root_release(vm, mark);
            return NJ_ERR;
        }
        nj_array_set_ref(frames, (nj_u4)i, img);
    }
    si_set_ref(vm, self, NJ_C_SISPRITE2, "frames",
               "[L" NJ_C_IMAGE ";", frames);
    gam_sprite_set_int(vm, self, "numFrames", nf);
    gam_sprite_set_int(vm, self, "frame", 0);
    gam_sprite_set_int(vm, self, "x", 0);
    gam_sprite_set_int(vm, self, "y", 0);
    gam_sprite_set_int(vm, self, "collX", 0);
    gam_sprite_set_int(vm, self, "collY", 0);
    gam_sprite_set_int(vm, self, "collW", w);
    gam_sprite_set_int(vm, self, "collH", fh);
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_gamsprite_init_bytes)
{
    nj_ref self = NJ_THIS(args);
    nj_ref pix = NJ_ARG_REF(args, 0);
    nj_ref mask = NJ_ARG_REF(args, 4);
    nj_s4 width = NJ_ARG_INT(args, 2), height = NJ_ARG_INT(args, 3);
    nj_s4 nf = NJ_ARG_INT(args, 6);
    nj_ref full = NULL, msk = NULL;
    nj_status st;
    nj_u4 mark;
    int total_h;

    if (width <= 0 || height <= 0 || nf < 1 ||
        (long long)height * nf > 0x7FFFFFFFLL) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad sprite dimensions");
    }
    total_h = height * nf;
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    full = si_image_bitmap(vm, pix, width, total_h, 0);
    if (!full) { nj_root_release(vm, mark); return NJ_ERR; }
    full = nj_root(vm, full);
    if (mask) {
        msk = si_image_bitmap(vm, mask, width, total_h, 0);
        if (!msk) { nj_root_release(vm, mark); return NJ_ERR; }
        msk = nj_root(vm, msk);
    }
    st = gam_sprite_install(vm, self, full, msk, nf);
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_gamsprite_init_images)
{
    nj_ref self = NJ_THIS(args);
    nj_ref full = NJ_ARG_REF(args, 0), mask = NJ_ARG_REF(args, 1);
    nj_s4 nf = NJ_ARG_INT(args, 2);
    nj_u4 mark;
    nj_status st;

    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    full = full ? nj_root(vm, full) : NULL;
    mask = mask ? nj_root(vm, mask) : NULL;
    st = gam_sprite_install(vm, self, full, mask, nf);
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_gamsprite_init_ext)
{
    nj_ref self = NJ_THIS(args);
    nj_ref pe = NJ_ARG_REF(args, 0), me = NJ_ARG_REF(args, 1);
    nj_ref full = pe ? si_ref(vm, pe, NJ_C_SIXIMG, "image",
                              "L" NJ_C_IMAGE ";") : NULL;
    nj_ref mask = me ? si_ref(vm, me, NJ_C_SIXIMG, "image",
                              "L" NJ_C_IMAGE ";") : NULL;
    nj_s4 nf = NJ_ARG_INT(args, 2);
    nj_u4 mark;
    nj_status st;

    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    full = full ? nj_root(vm, full) : NULL;
    mask = mask ? nj_root(vm, mask) : NULL;
    st = gam_sprite_install(vm, self, full, mask, nf);
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_gamsprite_set_frame)
{
    nj_ref self = NJ_THIS(args);
    /* The Siemens stub stores the number as given; paint skips an out of
     * range frame instead of the setter rejecting it. */
    gam_sprite_set_int(vm, self, "frame", NJ_ARG_INT(args, 0));
    return NJ_OK;
}

NJFN(siemens_gamsprite_get_frame)
{
    ret->i = gam_sprite_int(vm, NJ_THIS(args), "frame");
    return NJ_OK;
}

NJFN(siemens_gamsprite_set_position)
{
    nj_ref self = NJ_THIS(args);
    gam_sprite_set_int(vm, self, "x", NJ_ARG_INT(args, 0));
    gam_sprite_set_int(vm, self, "y", NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(siemens_gamsprite_get_x) { ret->i = gam_sprite_int(vm, NJ_THIS(args), "x"); return NJ_OK; }
NJFN(siemens_gamsprite_get_y) { ret->i = gam_sprite_int(vm, NJ_THIS(args), "y"); return NJ_OK; }

NJFN(siemens_gamsprite_set_coll)
{
    nj_ref self = NJ_THIS(args);
    gam_sprite_set_int(vm, self, "collX", NJ_ARG_INT(args, 0));
    gam_sprite_set_int(vm, self, "collY", NJ_ARG_INT(args, 1));
    gam_sprite_set_int(vm, self, "collW", NJ_ARG_INT(args, 2));
    gam_sprite_set_int(vm, self, "collH", NJ_ARG_INT(args, 3));
    return NJ_OK;
}

static void gam_sprite_bounds(nj_vm *vm, nj_ref s, nj_s4 *l, nj_s4 *t,
                              nj_s4 *r, nj_s4 *b)
{
    *l = gam_sprite_int(vm, s, "x") + gam_sprite_int(vm, s, "collX");
    *t = gam_sprite_int(vm, s, "y") + gam_sprite_int(vm, s, "collY");
    *r = *l + gam_sprite_int(vm, s, "collW");
    *b = *t + gam_sprite_int(vm, s, "collH");
}

NJFN(siemens_gamsprite_collides)
{
    nj_ref self = NJ_THIS(args), other = NJ_ARG_REF(args, 0);
    nj_s4 l, t, r, b, ol, ot, orr, ob;
    if (!other) {
        return nj_throw(vm, "java/lang/NullPointerException", "sprite");
    }
    gam_sprite_bounds(vm, self, &l, &t, &r, &b);
    gam_sprite_bounds(vm, other, &ol, &ot, &orr, &ob);
    ret->i = (l < orr && ol < r && t < ob && ot < b) ? 1 : 0;
    return NJ_OK;
}

NJFN(siemens_gamsprite_collides_pos)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 px = NJ_ARG_INT(args, 0), py = NJ_ARG_INT(args, 1);
    nj_s4 l, t, r, b;
    gam_sprite_bounds(vm, self, &l, &t, &r, &b);
    ret->i = (px >= l && px < r && py >= t && py < b) ? 1 : 0;
    return NJ_OK;
}

NJFN(siemens_gamsprite_paint)
{
    nj_ref self = NJ_THIS(args);
    nj_ref g = NJ_ARG_REF(args, 0);
    nj_ref frames = si_ref(vm, self, NJ_C_SISPRITE2, "frames",
                           "[L" NJ_C_IMAGE ";");
    nj_s4 f = gam_sprite_int(vm, self, "frame"), n;
    nj_ref img;
    nj_value a[4];

    if (!g || !frames) return NJ_OK;
    n = gam_sprite_int(vm, self, "numFrames");
    if (f < 0 || f >= n) return NJ_OK;
    img = nj_array_get_ref(frames, (nj_u4)f);
    if (!img) return NJ_OK;
    a[0].r = img;
    a[1].i = gam_sprite_int(vm, self, "x") + NJ_ARG_INT(args, 1);
    a[2].i = gam_sprite_int(vm, self, "y") + NJ_ARG_INT(args, 2);
    a[3].i = 0;
    (void)nj_call(vm, g, NJ_C_GRAPHICS, "drawImage",
                  "(L" NJ_C_IMAGE ";III)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.game.TiledBackground                                */
/* ------------------------------------------------------------------ */
static nj_status tbg_setup(nj_vm *vm, nj_ref self, nj_ref tile,
                           nj_ref mask, nj_ref map, nj_s4 wt, nj_s4 ht)
{
    int w = 0, h = 0, mw = 0, mh = 0, tile_count, i;
    nj_u4 maplen;
    nj_s1 *mb;
    nj_ref frames;
    nj_u4 mark;

    if (!tile || !map) {
        return nj_throw(vm, "java/lang/NullPointerException", "tile or map");
    }
    if (!nj_midp_image_size(vm, tile, &w, &h) || w != 8 || h <= 0 ||
        h % 8 != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "tile image width must be 8 and height a multiple of 8");
    }
    if (mask && (!nj_midp_image_size(vm, mask, &mw, &mh) ||
                 mw != 8 || mh != h)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad tile mask");
    }
    if (wt < 0 || ht < 0 ||
        (unsigned long long)wt * (unsigned long long)ht > 0x7FFFFFFFULL) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad map size");
    }
    maplen = nj_array_length(map);
    if (maplen < (nj_u4)(wt * ht)) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "map is too short");
    }
    tile_count = h / 8;
    mb = (nj_s1 *)nj_array_data(map);
    for (i = 0; i < wt * ht; i++) {
        /* 0 is the transparent tile, 1 and 2 are the white and black
         * tiles, and the bitmap's own tiles start at 3 - the same layout
         * the reference keeps in its `pixels` array. */
        if (mb[i] < 0 || mb[i] >= tile_count + 3) {
            return nj_throw(vm, "java/lang/IllegalArgumentException",
                            "invalid tile number in the map");
        }
    }
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    tile = nj_root(vm, tile);
    mask = mask ? nj_root(vm, mask) : NULL;
    map = nj_root(vm, map);
    frames = nj_root(vm, nj_object_array_new(vm, NJ_C_IMAGE,
                                            (nj_u4)(tile_count + 3)));
    if (!frames) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    for (i = 0; i < 3; i++) {
        nj_ref im = nj_midp_image_new(vm, 8, 8, 1);
        nj_u4 *px;
        int k;
        if (!im) { nj_root_release(vm, mark); return NJ_ERR; }
        px = nj_midp_image_pixels(vm, im);
        if (px) {
            nj_u4 fill = i == 1 ? 0xFFFFFFFFu :
                         i == 2 ? 0xFF000000u : 0x00000000u;
            for (k = 0; k < 64; k++) px[k] = fill;
        }
        nj_array_set_ref(frames, (nj_u4)i, im);
    }
    for (i = 0; i < tile_count; i++) {
        nj_ref im = si_image_copy_region(vm, tile, 0, i * 8, 8, 8,
                                         mask, 0, i * 8);
        if (!im) { nj_root_release(vm, mark); return NJ_ERR; }
        nj_array_set_ref(frames, (nj_u4)(i + 3), im);
    }
    si_set_ref(vm, self, NJ_C_SITBG, "pixels",
               "[L" NJ_C_IMAGE ";", frames);
    si_set_ref(vm, self, NJ_C_SITBG, "map", "[B", map);
    si_set_int(vm, self, NJ_C_SITBG, "widthInTiles", wt);
    si_set_int(vm, self, NJ_C_SITBG, "heightInTiles", ht);
    si_set_int(vm, self, NJ_C_SITBG, "posx", 0);
    si_set_int(vm, self, NJ_C_SITBG, "posy", 0);
    si_set_bool(vm, self, NJ_C_SIGOBJ, "visible", 1);
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_tbg_init_bytes)
{
    nj_ref self = NJ_THIS(args);
    nj_ref pix = NJ_ARG_REF(args, 0), mask = NJ_ARG_REF(args, 1);
    nj_ref map = NJ_ARG_REF(args, 2);
    nj_s4 wt = NJ_ARG_INT(args, 3), ht = NJ_ARG_INT(args, 4);
    nj_ref tile = NULL, msk = NULL;
    nj_u4 mark;
    if (!pix) return nj_throw(vm, "java/lang/NullPointerException", "pixels");
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    tile = nj_root(vm, si_image_bitmap(vm, pix, 8,
                                      (int)nj_array_length(pix), 0));
    if (!tile) { nj_root_release(vm, mark); return NJ_ERR; }
    if (mask) {
        msk = si_image_bitmap(vm, mask, 8, (int)nj_array_length(mask), 0);
        if (!msk) { nj_root_release(vm, mark); return NJ_ERR; }
        msk = nj_root(vm, msk);
    }
    {
        nj_status st = tbg_setup(vm, self, tile, msk, map, wt, ht);
        nj_root_release(vm, mark);
        return st;
    }
}

NJFN(siemens_tbg_init_images)
{
    nj_ref self = NJ_THIS(args);
    nj_ref tile = NJ_ARG_REF(args, 0), mask = NJ_ARG_REF(args, 1);
    nj_ref map = NJ_ARG_REF(args, 2);
    nj_s4 wt = NJ_ARG_INT(args, 3), ht = NJ_ARG_INT(args, 4);
    nj_u4 mark;
    nj_status st;
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    tile = tile ? nj_root(vm, tile) : NULL;
    mask = mask ? nj_root(vm, mask) : NULL;
    st = tbg_setup(vm, self, tile, mask, map, wt, ht);
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_tbg_init_ext)
{
    nj_ref self = NJ_THIS(args);
    nj_ref pe = NJ_ARG_REF(args, 0), me = NJ_ARG_REF(args, 1);
    nj_ref tile = pe ? si_ref(vm, pe, NJ_C_SIXIMG, "image",
                              "L" NJ_C_IMAGE ";") : NULL;
    nj_ref mask = me ? si_ref(vm, me, NJ_C_SIXIMG, "image",
                              "L" NJ_C_IMAGE ";") : NULL;
    nj_ref map = NJ_ARG_REF(args, 2);
    nj_s4 wt = NJ_ARG_INT(args, 3), ht = NJ_ARG_INT(args, 4);
    nj_u4 mark = nj_root_mark(vm);
    nj_status st;
    self = nj_root(vm, self);
    tile = tile ? nj_root(vm, tile) : NULL;
    mask = mask ? nj_root(vm, mask) : NULL;
    st = tbg_setup(vm, self, tile, mask, map, wt, ht);
    nj_root_release(vm, mark);
    return st;
}

NJFN(siemens_tbg_set_pos)
{
    nj_ref self = NJ_THIS(args);
    si_set_int(vm, self, NJ_C_SITBG, "posx", NJ_ARG_INT(args, 0));
    si_set_int(vm, self, NJ_C_SITBG, "posy", NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(siemens_tbg_paint)
{
    nj_ref self = NJ_THIS(args);
    nj_ref g = NJ_ARG_REF(args, 0);
    nj_ref frames = si_ref(vm, self, NJ_C_SITBG, "pixels", "[L" NJ_C_IMAGE ";");
    nj_ref map = si_ref(vm, self, NJ_C_SITBG, "map", "[B");
    int x = NJ_ARG_INT(args, 1), y = NJ_ARG_INT(args, 2);
    int posx, posy, wt, ht, i, j;
    nj_s1 *mb;

    if (!g || !frames || !map) return NJ_OK;
    if (!si_get_bool(vm, self, NJ_C_SIGOBJ, "visible")) return NJ_OK;
    posx = si_int(vm, self, NJ_C_SITBG, "posx");
    posy = si_int(vm, self, NJ_C_SITBG, "posy");
    wt = si_int(vm, self, NJ_C_SITBG, "widthInTiles");
    ht = si_int(vm, self, NJ_C_SITBG, "heightInTiles");
    x += posx;
    y += posy;
    mb = (nj_s1 *)nj_array_data(map);
    for (i = y / 8; i < ht; i++) {
        for (j = x / 8; j < wt; j++) {
            int idx = (int)mb[i * wt + j] & 0xFF;
            nj_ref img;
            nj_value a[4];
            if (idx < 0 || idx >= (int)nj_array_length(frames)) continue;
            img = nj_array_get_ref(frames, (nj_u4)idx);
            if (!img) continue;
            a[0].r = img;
            a[1].i = -posx + j * 8;
            a[2].i = -posy + i * 8;
            a[3].i = 0;
            if (nj_call(vm, g, NJ_C_GRAPHICS, "drawImage",
                        "(L" NJ_C_IMAGE ";III)V", a, NULL) != NJ_OK) {
                return NJ_ERR;
            }
        }
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.ui.Image                                            */
/* ------------------------------------------------------------------ */
NJFN(siemens_ui_create_rgb)
{
    nj_ref data = NJ_ARG_REF(args, 0);
    nj_s4 w = NJ_ARG_INT(args, 1), h = NJ_ARG_INT(args, 2);
    nj_ref img;
    if (w <= 0 || h <= 0 ||
        (unsigned long long)w * (unsigned long long)h > 0x7FFFFFFFULL) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "bad size");
    }
    if (si_array_arg(vm, data, NULL) == NULL) return NJ_ERR;
    if (nj_array_length(data) < (nj_u4)(w * h)) {
        return nj_throw(vm, "java/lang/ArrayIndexOutOfBoundsException",
                        "pixel data is too short");
    }
    img = si_image_bitmap(vm, data, w, h, 2);
    if (!img) return NJ_ERR;
    ret->r = img;
    return NJ_OK;
}

NJFN(siemens_ui_create_bitmap)
{
    nj_ref data = NJ_ARG_REF(args, 0);
    nj_s4 w = NJ_ARG_INT(args, 1), h = NJ_ARG_INT(args, 2);
    nj_ref img;
    (void)si_array_arg(vm, data, NULL);
    if (nj_has_exception(vm)) return NJ_ERR;
    img = si_image_bitmap(vm, data, w, h, 0);
    if (!img) return NJ_ERR;
    ret->r = img;
    return NJ_OK;
}

NJFN(siemens_ui_create_transparent_bitmap)
{
    nj_ref data = NJ_ARG_REF(args, 0);
    nj_s4 w = NJ_ARG_INT(args, 1), h = NJ_ARG_INT(args, 2);
    nj_ref img;
    (void)si_array_arg(vm, data, NULL);
    if (nj_has_exception(vm)) return NJ_ERR;
    img = si_image_bitmap(vm, data, w, h, 1);
    if (!img) return NJ_ERR;
    si_image_set_2bpp(vm, img, 1);
    ret->r = img;
    return NJ_OK;
}

NJFN(siemens_ui_create_no_scale)
{
    nj_ref name = NJ_ARG_REF(args, 0);
    nj_value a[1];
    if (!name) return nj_throw(vm, "java/lang/NullPointerException", "name");
    a[0].r = name;
    (void)nj_call_static(vm, NJ_C_IMAGE, "createImage",
                         "(Ljava/lang/String;)L" NJ_C_IMAGE ";", a, ret);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

static nj_status si_mirror(nj_vm *vm, nj_ref img, int horiz)
{
    int w = 0, h = 0, x, y;
    nj_u4 *px;
    if (!img) return nj_throw(vm, "java/lang/NullPointerException", "image");
    if (!nj_midp_image_size(vm, img, &w, &h)) return NJ_OK;
    px = nj_midp_image_pixels(vm, img);
    if (!px) return NJ_OK;
    if (horiz) {
        for (y = 0; y < h; y++) {
            for (x = 0; x < w / 2; x++) {
                nj_u4 t = px[y * w + x];
                px[y * w + x] = px[y * w + (w - 1 - x)];
                px[y * w + (w - 1 - x)] = t;
            }
        }
    } else {
        for (y = 0; y < h / 2; y++) {
            for (x = 0; x < w; x++) {
                nj_u4 t = px[y * w + x];
                px[y * w + x] = px[(h - 1 - y) * w + x];
                px[(h - 1 - y) * w + x] = t;
            }
        }
    }
    return NJ_OK;
}

NJFN(siemens_ui_mirror_h)
{
    return si_mirror(vm, NJ_ARG_REF(args, 0), 1);
}

NJFN(siemens_ui_mirror_v)
{
    return si_mirror(vm, NJ_ARG_REF(args, 0), 0);
}

NJFN(siemens_ui_get_native)
{
    ret->r = NJ_ARG_REF(args, 0);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.io.File                                             */
/* ------------------------------------------------------------------ */
#define SI_FILE_SLOTS 16
typedef struct si_file_slot {
    nj_file f;
    int used;
    char path[1024];
} si_file_slot;

typedef struct si_siemens_state {
    si_file_slot files[SI_FILE_SLOTS];
} si_siemens_state;

static si_file_slot *si_file_slots(nj_vm *vm)
{
    si_siemens_state *s = vm ? vm->siemens_state : NULL;

    if (!s) {
        s = (si_siemens_state *)nj_host_alloc(vm, sizeof(*s));
        if (s) vm->siemens_state = s;
    }
    return s ? s->files : NULL;
}

void nj_siemens_dispose(nj_vm *vm)
{
    si_siemens_state *s;
    int i;

    if (!vm || !(s = (si_siemens_state *)vm->siemens_state)) return;
    for (i = 0; i < SI_FILE_SLOTS; i++) {
        if (s->files[i].used) {
            if (vm->port && vm->port->file_close) {
                vm->port->file_close(vm->port->ud, &s->files[i].f);
            }
            s->files[i].used = 0;
        }
    }
    nj_host_free(vm, s);
    vm->siemens_state = NULL;
}

static int si_fd_index(nj_s4 fd)
{
    return (fd >= 1 && fd <= SI_FILE_SLOTS) ? (int)fd - 1 : -1;
}

static const char *si_path(const char *in, char *out, int cap)
{
    const char *p = in;
    int n = 0;
    if (!p) return NULL;
    if (strstr(p, "://")) {
        p = strstr(p, "://") + 3;
        while (*p && *p != '/') p++;
        if (*p == '/') p++;
    } else if (p[0] && p[1] == ':') {
        p += 2;
    }
    while (*p == '/') p++;
    while (*p && n < cap - 1) {
        out[n++] = (*p == '\\') ? '/' : *p;
        p++;
    }
    out[n] = 0;
    return out;
}

static int si_file_open_path(nj_vm *vm, const char *name, int create, nj_file *out)
{
    char path[1024];
    const char *p = si_path(name, path, (int)sizeof(path));
    if (!p || !vm->port || !vm->port->file_open) return 0;
    if (vm->port->file_open(vm->port->ud, p, "r+b", out) == NJ_OK) return 1;
    if (create && vm->port->file_open(vm->port->ud, p, "wb", out) == NJ_OK) {
        return 1;
    }
    return 0;
}

NJFN(siemens_file_init) { (void)args; return NJ_OK; }

NJFN(siemens_file_open)
{
    nj_ref ns = NJ_ARG_REF(args, 0);
    si_file_slot *slots = si_file_slots(vm);
    char name[1024];
    int i;
    if (!ns) return nj_throw(vm, "java/lang/NullPointerException", "name");
    if (!slots) { ret->i = -1; return NJ_OK; }
    nj_string_to_utf8(ns, name, (int)sizeof(name));
    for (i = 0; i < SI_FILE_SLOTS; i++) {
        if (!slots[i].used &&
            si_file_open_path(vm, name, 1, &slots[i].f)) {
            si_path(name, slots[i].path, (int)sizeof(slots[i].path));
            slots[i].used = 1;
            ret->i = i + 1;
            return NJ_OK;
        }
    }
    ret->i = -1;
    return NJ_OK;
}

NJFN(siemens_file_close)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    if (k < 0 || !slots || !slots[k].used) { ret->i = -1; return NJ_OK; }
    if (vm->port && vm->port->file_close) vm->port->file_close(vm->port->ud, &slots[k].f);
    slots[k].used = 0;
    ret->i = k + 1;
    return NJ_OK;
}

NJFN(siemens_file_read)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    nj_ref buf = NJ_ARG_REF(args, 1);
    nj_s4 off = NJ_ARG_INT(args, 2), len = NJ_ARG_INT(args, 3);
    if (k < 0 || !slots || !slots[k].used || !buf || off < 0 || len < 0 ||
        (nj_u4)off + (nj_u4)len > nj_array_length(buf)) {
        ret->i = -1;
        return NJ_OK;
    }
    if (!vm->port || !vm->port->file_read) { ret->i = -1; return NJ_OK; }
    ret->i = vm->port->file_read(vm->port->ud, &slots[k].f,
                                 (nj_u1 *)nj_array_data(buf) + off, (nj_u4)len);
    return NJ_OK;
}

NJFN(siemens_file_write)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    nj_ref buf = NJ_ARG_REF(args, 1);
    nj_s4 off = NJ_ARG_INT(args, 2), len = NJ_ARG_INT(args, 3);
    if (k < 0 || !slots || !slots[k].used || !buf || off < 0 || len < 0 ||
        (nj_u4)off + (nj_u4)len > nj_array_length(buf)) {
        ret->i = -1;
        return NJ_OK;
    }
    if (!vm->port || !vm->port->file_write) { ret->i = -1; return NJ_OK; }
    ret->i = vm->port->file_write(vm->port->ud, &slots[k].f,
                                  (const nj_u1 *)nj_array_data(buf) + off,
                                  (nj_u4)len);
    return NJ_OK;
}

NJFN(siemens_file_seek)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    nj_s4 pos = NJ_ARG_INT(args, 1);
    if (k < 0 || !slots || !slots[k].used || pos < 0 || !vm->port ||
        !vm->port->file_seek) { ret->i = -1; return NJ_OK; }
    if (vm->port->file_seek(vm->port->ud, &slots[k].f, (nj_u4)pos) != 0) {
        ret->i = -1;
    } else {
        ret->i = (nj_s4)slots[k].f.pos;
    }
    return NJ_OK;
}

NJFN(siemens_file_length)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    ret->i = (k >= 0 && slots && slots[k].used) ? (nj_s4)slots[k].f.size : -1;
    return NJ_OK;
}

NJFN(siemens_file_exists)
{
    char path[1024];
    nj_ref ns = NJ_ARG_REF(args, 0);
    const char *p;
    int ok = 0;
    if (!ns) { ret->i = -1; return NJ_OK; }
    nj_string_to_utf8(ns, path, (int)sizeof(path));
    p = strchr(path, ':');
    if (p) memmove(path, p + 1 + (p[1] == '/' ? 1 : 0), strlen(p + 1 + (p[1] == '/' ? 1 : 0)) + 1);
    while (path[0] == '/') memmove(path, path + 1, strlen(path));
    if (vm->port && vm->port->file_exists &&
        vm->port->file_exists(vm->port->ud, path)) ok = 1;
    if (!ok && vm->port && vm->port->dir_open) {
        void *h = NULL;
        if (vm->port->dir_open(vm->port->ud, path, &h) == 0 && h) {
            ok = 1;
            if (vm->port->dir_close) vm->port->dir_close(vm->port->ud, h);
        }
    }
    ret->i = ok ? 1 : -1;
    return NJ_OK;
}

NJFN(siemens_file_delete)
{
    char path[1024], norm[1024];
    nj_ref ns = NJ_ARG_REF(args, 0);
    if (!ns || !vm->port || !vm->port->file_remove) { ret->i = -1; return NJ_OK; }
    nj_string_to_utf8(ns, path, (int)sizeof(path));
    if (si_path(path, norm, (int)sizeof(norm))) {
        ret->i = vm->port->file_remove(vm->port->ud, norm) == NJ_OK ? 1 : -1;
    } else ret->i = -1;
    return NJ_OK;
}

NJFN(siemens_file_is_dir)
{
    char path[1024];
    nj_ref ns = NJ_ARG_REF(args, 0);
    void *h = NULL;
    if (!ns || !vm->port || !vm->port->dir_open) { ret->i = 0; return NJ_OK; }
    nj_string_to_utf8(ns, path, (int)sizeof(path));
    while (path[0] == '/') memmove(path, path + 1, strlen(path));
    if (vm->port->dir_open(vm->port->ud, path, &h) == 0 && h) {
        if (vm->port->dir_close) vm->port->dir_close(vm->port->ud, h);
        ret->i = 1;
    } else ret->i = 0;
    return NJ_OK;
}

NJFN(siemens_file_rename)
{
    char a[1024], b[1024], norm[1024];
    nj_ref sa = NJ_ARG_REF(args, 0), sb = NJ_ARG_REF(args, 1);
    nj_file fi, fo;
    nj_u1 *tmp = NULL;
    nj_s4 n, total;
    int ok = 0;
    if (!sa || !sb || !vm->port || !vm->port->file_open) {
        ret->i = -1;
        return NJ_OK;
    }
    nj_string_to_utf8(sa, a, (int)sizeof(a));
    nj_string_to_utf8(sb, b, (int)sizeof(b));
    if (si_path(a, norm, (int)sizeof(norm))) {
        if (vm->port->file_open(vm->port->ud, norm, "rb", &fi) == NJ_OK) {
            total = (nj_s4)fi.size;
            tmp = (nj_u1 *)malloc((size_t)(total > 0 ? total : 1));
            if (tmp) {
                n = total > 0 && vm->port->file_read ?
                    vm->port->file_read(vm->port->ud, &fi, tmp, (nj_u4)total) : 0;
                if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fi);
                if (n >= 0) {
                    si_path(b, norm, (int)sizeof(norm));
                    if (vm->port->file_open(vm->port->ud, norm, "wb", &fo) == NJ_OK) {
                        nj_s4 w = (n > 0 && vm->port->file_write) ?
                            vm->port->file_write(vm->port->ud, &fo, tmp, (nj_u4)n) : 0;
                        if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fo);
                        if (w == n) {
                            si_path(a, norm, (int)sizeof(norm));
                            if (vm->port->file_remove) vm->port->file_remove(vm->port->ud, norm);
                            ok = 1;
                        }
                    }
                }
                free(tmp);
            }
        }
    }
    ret->i = ok ? 1 : -1;
    return NJ_OK;
}

NJFN(siemens_file_space)
{
    ret->i = 0x7FFFFFFF;
    return NJ_OK;
}

NJFN(siemens_file_list)
{
    char path[1024], names[256][64];
    nj_ref ns = NJ_ARG_REF(args, 0);
    void *h = NULL;
    int count = 0, i, isdir;
    nj_ref arr;
    if (!ns || !vm->port || !vm->port->dir_open || !vm->port->dir_next) {
        arr = nj_object_array_new(vm, "java/lang/String", 0);
        if (!arr) return NJ_ERR;
        ret->r = arr;
        return NJ_OK;
    }
    nj_string_to_utf8(ns, path, (int)sizeof(path));
    while (path[0] == '/') memmove(path, path + 1, strlen(path));
    if (vm->port->dir_open(vm->port->ud, path, &h) == 0 && h) {
        while (count < 256 &&
               vm->port->dir_next(vm->port->ud, h, names[count], 64,
                                  &isdir) == 1) {
            (void)isdir;
            count++;
        }
        if (vm->port->dir_close) vm->port->dir_close(vm->port->ud, h);
    }
    arr = nj_object_array_new(vm, "java/lang/String", (nj_u4)count);
    if (!arr) return NJ_ERR;
    for (i = 0; i < count; i++) {
        nj_ref s = nj_string_new(vm, names[i]);
        if (!s) return NJ_ERR;
        nj_array_set_ref(arr, (nj_u4)i, s);
    }
    ret->r = arr;
    return NJ_OK;
}

static int si_copy_path(nj_vm *vm, const char *src, const char *dst)
{
    char a[1024], b[1024];
    nj_file fi, fo;
    nj_u1 *tmp = NULL;
    nj_s4 total, n, w;

    if (!vm || !vm->port || !vm->port->file_open ||
        !vm->port->file_read || !vm->port->file_write) {
        return -1;
    }
    if (!si_path(src, a, (int)sizeof(a)) ||
        !si_path(dst, b, (int)sizeof(b))) {
        return -1;
    }
    if (vm->port->file_open(vm->port->ud, a, "rb", &fi) != NJ_OK) {
        return -1;
    }
    total = (nj_s4)fi.size;
    tmp = (nj_u1 *)malloc((size_t)(total > 0 ? total : 1));
    if (!tmp) {
        if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fi);
        return -1;
    }
    n = total > 0 ? vm->port->file_read(vm->port->ud, &fi, tmp,
                                        (nj_u4)total) : 0;
    if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fi);
    if (n < 0 || n != total) {
        free(tmp);
        return -1;
    }
    if (vm->port->file_open(vm->port->ud, b, "wb", &fo) != NJ_OK) {
        free(tmp);
        return -1;
    }
    w = n > 0 ? vm->port->file_write(vm->port->ud, &fo, tmp, (nj_u4)n) : 0;
    if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fo);
    free(tmp);
    return (w == n) ? 1 : -1;
}

NJFN(siemens_file_build_path)
{
    ret->r = NJ_ARG_REF(args, 0);
    return NJ_OK;
}

NJFN(siemens_file_check_name)
{
    char name[1024];
    nj_ref ns = NJ_ARG_REF(args, 0);
    if (!ns) return nj_throw(vm, "java/lang/NullPointerException", "name");
    nj_string_to_utf8(ns, name, (int)sizeof(name));
    ret->i = strchr(name, ':') ? 0 : 1;
    return NJ_OK;
}

NJFN(siemens_file_copy)
{
    char a[1024], b[1024];
    nj_ref sa = NJ_ARG_REF(args, 0), sb = NJ_ARG_REF(args, 1);
    if (!sa || !sb) return nj_throw(vm, "java/lang/NullPointerException", "file");
    nj_string_to_utf8(sa, a, (int)sizeof(a));
    nj_string_to_utf8(sb, b, (int)sizeof(b));
    ret->i = si_copy_path(vm, a, b);
    return NJ_OK;
}

NJFN(siemens_file_debug_write)
{
    char file[1024], norm[1024], info[1024];
    nj_ref sf = NJ_ARG_REF(args, 0), si = NJ_ARG_REF(args, 1);
    nj_file fi, fo;
    nj_u1 *buf;
    nj_s4 old, n, w, len;
    int ok = 0;

    if (!sf || !si || !vm->port || !vm->port->file_open ||
        !vm->port->file_write) {
        ret->i = -1;
        return NJ_OK;
    }
    nj_string_to_utf8(sf, file, (int)sizeof(file));
    nj_string_to_utf8(si, info, (int)sizeof(info));
    if (!si_path(file, norm, (int)sizeof(norm))) {
        ret->i = -1;
        return NJ_OK;
    }
    old = 0;
    if (vm->port->file_open(vm->port->ud, norm, "rb", &fi) == NJ_OK) {
        old = (nj_s4)fi.size;
        if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fi);
    }
    len = (nj_s4)strlen(info);
    buf = (nj_u1 *)malloc((size_t)(old + len + 1));
    if (!buf) {
        ret->i = -1;
        return NJ_OK;
    }
    n = 0;
    if (old > 0 &&
        vm->port->file_open(vm->port->ud, norm, "rb", &fi) == NJ_OK) {
        if (vm->port->file_read) {
            n = vm->port->file_read(vm->port->ud, &fi, buf, (nj_u4)old);
        }
        if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fi);
    }
    if (n == old) {
        memcpy(buf + old, info, (size_t)len);
        buf[old + len] = '\n';
        if (vm->port->file_open(vm->port->ud, norm, "wb", &fo) == NJ_OK) {
            w = vm->port->file_write(vm->port->ud, &fo, buf,
                                     (nj_u4)(old + len + 1));
            if (vm->port->file_close) vm->port->file_close(vm->port->ud, &fo);
            if (w == old + len + 1) ok = 1;
        }
    }
    free(buf);
    ret->i = ok ? 1 : -1;
    return NJ_OK;
}

NJFN(siemens_file_truncate)
{
    int k = si_fd_index(NJ_ARG_INT(args, 0));
    si_file_slot *slots = si_file_slots(vm);
    nj_s4 size = NJ_ARG_INT(args, 1);
    nj_u1 *buf;
    nj_s4 n = 0;
    nj_file fo;

    if (k < 0 || !slots || !slots[k].used || size < 0) return NJ_OK;
    if (size >= (nj_s4)slots[k].f.size) return NJ_OK;
    buf = (nj_u1 *)nj_host_alloc(vm, (nj_size)(size > 0 ? size : 1));
    if (!buf) return NJ_OK;
    if (slots[k].f.size > 0 && vm->port && vm->port->file_seek) {
        (void)vm->port->file_seek(vm->port->ud, &slots[k].f, 0);
    }
    if (size > 0 && vm->port && vm->port->file_read) {
        n = vm->port->file_read(vm->port->ud, &slots[k].f, buf,
                                (nj_u4)size);
    }
    if (vm->port && vm->port->file_close) {
        vm->port->file_close(vm->port->ud, &slots[k].f);
    }
    slots[k].used = 0;
    if (n == size && vm->port && vm->port->file_open &&
        vm->port->file_open(vm->port->ud, slots[k].path, "wb", &fo) ==
            NJ_OK) {
        if (size == 0 || (vm->port->file_write &&
                          vm->port->file_write(vm->port->ud, &fo, buf,
                                               (nj_u4)size) == size)) {
            slots[k].f = fo;
            slots[k].used = 1;
        } else if (vm->port->file_close) {
            vm->port->file_close(vm->port->ud, &fo);
        }
    }
    nj_host_free(vm, buf);
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.io.Connection, PlayerListener and misc              */
/* ------------------------------------------------------------------ */
static nj_field *si_static_field(nj_vm *vm, const char *cls,
                                 const char *name, const char *desc)
{
    return nj_field_lookup(vm, cls, name, desc, 1);
}

NJFN(siemens_conn_init)
{
    nj_ref self = NJ_THIS(args);
    si_set_ref(vm, self, NJ_C_SISMSCONN, "address",
               "Ljava/lang/String;", NJ_ARG_REF(args, 0));
    return NJ_OK;
}

NJFN(siemens_conn_set_listener)
{
    nj_field *f = si_static_field(vm, NJ_C_SISMSCONN, "listener",
                                  "L" NJ_C_SISMSLISTEN ";");
    if (!f) return NJ_OK;
    nj_field_write_ref(vm, NULL, f, NJ_ARG_REF(args, 0));
    return NJ_OK;
}

NJFN(siemens_conn_get_listener)
{
    nj_field *f = si_static_field(vm, NJ_C_SISMSCONN, "listener",
                                  "L" NJ_C_SISMSLISTEN ";");
    ret->r = f ? nj_field_read_ref(vm, NULL, f) : NULL;
    return NJ_OK;
}

NJFN(siemens_conn_send)
{
    nj_ref data = NJ_ARG_REF(args, 0);
    nj_field *f = si_static_field(vm, NJ_C_SISMSCONN, "listener",
                                  "L" NJ_C_SISMSLISTEN ";");
    nj_ref l = f ? nj_field_read_ref(vm, NULL, f) : NULL;
    nj_value a[1];
    if (!l) return NJ_OK;
    a[0].r = data;
    (void)nj_call(vm, l, NJ_C_SISMSLISTEN, "receiveData", "([B)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_sms_init) { (void)args; return NJ_OK; }
NJFN(siemens_sms_send_str)
{
    nj_ref n = NJ_ARG_REF(args, 0), s = NJ_ARG_REF(args, 1);
    (void)n; (void)s;
    ret->i = 0;
    return NJ_OK;
}
NJFN(siemens_sms_send_bytes)
{
    nj_ref n = NJ_ARG_REF(args, 0), s = NJ_ARG_REF(args, 1);
    (void)n; (void)s;
    ret->i = 0;
    return NJ_OK;
}

NJFN(siemens_debug_breakpoint) { return NJ_OK; }
NJFN(siemens_nativemem_init) { return NJ_OK; }

NJFN(siemens_stringconverter_gsm)
{
    nj_ref s = NJ_ARG_REF(args, 0);
    const nj_u2 *ch;
    nj_u4 n, i;
    nj_ref out;
    nj_u1 *dst;
    if (!s) return nj_throw(vm, "java/lang/NullPointerException", "string");
    n = nj_string_length(s);
    ch = nj_string_data(s);
    out = nj_byte_array_new(vm, n);
    if (!out) return NJ_ERR;
    dst = (nj_u1 *)nj_array_data(out);
    for (i = 0; i < n; i++) {
        dst[i] = ch[i] < 0x80 ? (nj_u1)ch[i] : (nj_u1)'?';
    }
    ret->r = out;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.color_game.GameCanvas / TiledLayer                  */
/* ------------------------------------------------------------------ */
NJFN(siemens_cgc_init)
{
    nj_ref self = NJ_THIS(args);
    nj_value a[1];
    a[0].i = NJ_ARG_INT(args, 0);
    (void)nj_call_special(vm, self, NJ_C_SIGC_BASE, "<init>", "(Z)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_cgc_flush)
{
    (void)nj_call(vm, NJ_THIS(args), NJ_C_SIGC_BASE, "flushGraphics",
                  "()V", NULL, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_cgc_key_pressed)
{
    nj_ref self = NJ_THIS(args);
    nj_value a[1];
    a[0].i = NJ_ARG_INT(args, 0);
    (void)nj_call(vm, self, NJ_C_SIGC_BASE, "keyPressed", "(I)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

static void tlayer_set_int(nj_vm *vm, nj_ref self, const char *name, nj_s4 v)
{
    si_set_int(vm, self, NJ_C_SITLAYER, name, v);
}

static nj_s4 tlayer_get_int(nj_vm *vm, nj_ref self, const char *name)
{
    return si_int(vm, self, NJ_C_SITLAYER, name);
}

static void tlayer_base_int(nj_vm *vm, nj_ref self, const char *name,
                            nj_s4 v)
{
    nj_field *f = siemens_f(vm, NJ_C_LAYER, name, "I", 0);
    if (f) nj_iput(vm, self, f, v);
}

static nj_s4 tlayer_base_get(nj_vm *vm, nj_ref self, const char *name)
{
    nj_field *f = siemens_f(vm, NJ_C_LAYER, name, "I", 0);
    return f ? nj_iget(vm, self, f) : 0;
}

static nj_s4 tlayer_base_visible(nj_vm *vm, nj_ref self)
{
    nj_field *f = siemens_f(vm, NJ_C_LAYER, NJ_F_L_VISIBLE, "Z", 0);
    return f ? nj_iget(vm, self, f) : 1;
}

NJFN(siemens_tlayer_init)
{
    nj_ref self = NJ_THIS(args);
    nj_ref img = NJ_ARG_REF(args, 2);
    nj_s4 cols = NJ_ARG_INT(args, 0), rows = NJ_ARG_INT(args, 1);
    nj_s4 tw = NJ_ARG_INT(args, 3), tile_h = NJ_ARG_INT(args, 4);
    int iw = 0, ih = 0, frames;
    nj_value a[2];
    nj_ref tiles;
    nj_u4 mark;

    if (!img) return nj_throw(vm, "java/lang/NullPointerException", "image");
    if (cols < 1 || rows < 1 || tw < 1 || tile_h < 1 ||
        !nj_midp_image_size(vm, img, &iw, &ih) ||
        iw % tw != 0 || ih % tile_h != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad tiled layer");
    }
    (void)a;
    if (nj_call_special(vm, self, NJ_C_LAYER, "<init>", "()V",
                        NULL, NULL) != NJ_OK) return NJ_ERR;
    tlayer_set_int(vm, self, "tileWidth", tw);
    tlayer_set_int(vm, self, "tileHeight", tile_h);
    tlayer_set_int(vm, self, "columns", cols);
    tlayer_set_int(vm, self, "rows", rows);
    frames = (iw / tw) * (ih / tile_h);
    tlayer_set_int(vm, self, "tileCount", frames);
    tlayer_base_int(vm, self, NJ_F_L_X, 0);
    tlayer_base_int(vm, self, NJ_F_L_Y, 0);
    tlayer_base_int(vm, self, NJ_F_L_W, cols * tw);
    tlayer_base_int(vm, self, NJ_F_L_H, rows * tile_h);
    {
        nj_field *f = siemens_f(vm, NJ_C_LAYER, NJ_F_L_VISIBLE, "Z", 0);
        if (f) nj_iput(vm, self, f, 1);
    }
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    img = nj_root(vm, img);
    si_set_ref(vm, self, NJ_C_SITLAYER, "image", "L" NJ_C_IMAGE ";", img);
    tiles = nj_array_new(vm, "I", (nj_u4)(cols * rows));
    if (!tiles) { nj_root_release(vm, mark); return NJ_ERR; }
    si_set_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I", tiles);
    nj_root_release(vm, mark);
    return NJ_OK;
}

static int tlayer_tile_valid(nj_vm *vm, nj_ref self, nj_s4 tile);

NJFN(siemens_tlayer_set_cell)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 col = NJ_ARG_INT(args, 0), row = NJ_ARG_INT(args, 1);
    nj_s4 tile = NJ_ARG_INT(args, 2);
    nj_s4 cols = tlayer_get_int(vm, self, "columns");
    nj_s4 rows = tlayer_get_int(vm, self, "rows");
    nj_ref tiles = si_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I");
    if (col < 0 || col >= cols || row < 0 || row >= rows || !tiles) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "tile cell");
    }
    if (!tlayer_tile_valid(vm, self, tile)) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "tile index");
    }
    nj_array_set_int(tiles, (nj_u4)(row * cols + col), tile);
    return NJ_OK;
}

NJFN(siemens_tlayer_get_cell)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 col = NJ_ARG_INT(args, 0), row = NJ_ARG_INT(args, 1);
    nj_s4 cols = tlayer_get_int(vm, self, "columns");
    nj_s4 rows = tlayer_get_int(vm, self, "rows");
    nj_ref tiles = si_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I");
    if (col < 0 || col >= cols || row < 0 || row >= rows || !tiles) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "tile cell");
    }
    ret->i = nj_array_get_int(tiles, (nj_u4)(row * cols + col));
    return NJ_OK;
}

NJFN(siemens_tlayer_columns)
{
    ret->i = tlayer_get_int(vm, NJ_THIS(args), "columns");
    return NJ_OK;
}

NJFN(siemens_tlayer_rows)
{
    ret->i = tlayer_get_int(vm, NJ_THIS(args), "rows");
    return NJ_OK;
}

static int tlayer_tile_valid(nj_vm *vm, nj_ref self, nj_s4 tile)
{
    nj_ref anim;
    nj_s4 n;
    if (tile == 0) return 1;
    if (tile > 0) {
        return tile <= tlayer_get_int(vm, self, "tileCount");
    }
    anim = si_ref(vm, self, NJ_C_SITLAYER, "animated", "[I");
    n = -tile;
    return anim != NULL && n > 0 && n < (nj_s4)nj_array_length(anim);
}

NJFN(siemens_tlayer_get_cell_width)
{
    ret->i = tlayer_get_int(vm, NJ_THIS(args), "tileWidth");
    return NJ_OK;
}

NJFN(siemens_tlayer_get_cell_height)
{
    ret->i = tlayer_get_int(vm, NJ_THIS(args), "tileHeight");
    return NJ_OK;
}

NJFN(siemens_tlayer_create_animated)
{
    nj_ref self = NJ_THIS(args);
    nj_ref old = si_ref(vm, self, NJ_C_SITLAYER, "animated", "[I");
    nj_ref arr;
    nj_s4 static_index = NJ_ARG_INT(args, 0);
    nj_s4 oldlen, i;
    nj_u4 mark;

    if (static_index < 0 ||
        static_index > tlayer_get_int(vm, self, "tileCount")) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "animated tile");
    }
    oldlen = old ? (nj_s4)nj_array_length(old) : 1;
    arr = nj_array_new(vm, "I", (nj_u4)(oldlen + 1));
    if (!arr) return NJ_ERR;
    for (i = 0; old && i < oldlen; i++) {
        nj_array_set_int(arr, (nj_u4)i, nj_array_get_int(old, (nj_u4)i));
    }
    nj_array_set_int(arr, (nj_u4)oldlen, static_index);
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    (void)nj_root(vm, arr);
    si_set_ref(vm, self, NJ_C_SITLAYER, "animated", "[I", arr);
    nj_root_release(vm, mark);
    ret->i = -oldlen;
    return NJ_OK;
}

NJFN(siemens_tlayer_set_animated)
{
    nj_ref self = NJ_THIS(args);
    nj_ref anim = si_ref(vm, self, NJ_C_SITLAYER, "animated", "[I");
    nj_s4 idx = -NJ_ARG_INT(args, 0);
    nj_s4 static_index = NJ_ARG_INT(args, 1);
    if (static_index < 0 ||
        static_index > tlayer_get_int(vm, self, "tileCount")) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "static tile");
    }
    if (!anim || idx <= 0 || idx >= (nj_s4)nj_array_length(anim)) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "animated tile");
    }
    nj_array_set_int(anim, (nj_u4)idx, static_index);
    return NJ_OK;
}

NJFN(siemens_tlayer_get_animated)
{
    nj_ref self = NJ_THIS(args);
    nj_ref anim = si_ref(vm, self, NJ_C_SITLAYER, "animated", "[I");
    nj_s4 idx = -NJ_ARG_INT(args, 0);
    if (!anim || idx <= 0 || idx >= (nj_s4)nj_array_length(anim)) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "animated tile");
    }
    ret->i = nj_array_get_int(anim, (nj_u4)idx);
    return NJ_OK;
}

NJFN(siemens_tlayer_fill_cells)
{
    nj_ref self = NJ_THIS(args);
    nj_s4 col = NJ_ARG_INT(args, 0), row = NJ_ARG_INT(args, 1);
    nj_s4 num_cols = NJ_ARG_INT(args, 2), num_rows = NJ_ARG_INT(args, 3);
    nj_s4 tile = NJ_ARG_INT(args, 4);
    nj_s4 cols = tlayer_get_int(vm, self, "columns");
    nj_s4 rows = tlayer_get_int(vm, self, "rows");
    nj_ref tiles = si_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I");
    nj_s4 r, c;
    if (num_cols < 0 || num_rows < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "negative count");
    }
    if (!tiles || col < 0 || row < 0 || col >= cols || row >= rows ||
        col + num_cols > cols || row + num_rows > rows) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "fillCells");
    }
    if (!tlayer_tile_valid(vm, self, tile)) {
        return nj_throw(vm, "java/lang/IndexOutOfBoundsException",
                        "tile index");
    }
    for (r = row; r < row + num_rows; r++) {
        for (c = col; c < col + num_cols; c++) {
            nj_array_set_int(tiles, (nj_u4)(r * cols + c), tile);
        }
    }
    return NJ_OK;
}

NJFN(siemens_tlayer_set_tileset)
{
    nj_ref self = NJ_THIS(args);
    nj_ref img = NJ_ARG_REF(args, 0);
    nj_s4 tw = NJ_ARG_INT(args, 1), tile_h = NJ_ARG_INT(args, 2);
    nj_s4 cols = tlayer_get_int(vm, self, "columns");
    nj_s4 rows = tlayer_get_int(vm, self, "rows");
    nj_s4 old_frames = tlayer_get_int(vm, self, "tileCount");
    nj_s4 new_frames;
    int iw = 0, ih = 0;
    nj_u4 mark;
    nj_ref tiles = si_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I");

    if (!img) return nj_throw(vm, "java/lang/NullPointerException", "image");
    if (tw < 1 || tile_h < 1 ||
        !nj_midp_image_size(vm, img, &iw, &ih) ||
        iw % tw != 0 || ih % tile_h != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException",
                        "bad tile set");
    }
    new_frames = (iw / tw) * (ih / tile_h);
    tlayer_base_int(vm, self, NJ_F_L_W, cols * tw);
    tlayer_base_int(vm, self, NJ_F_L_H, rows * tile_h);
    tlayer_set_int(vm, self, "tileWidth", tw);
    tlayer_set_int(vm, self, "tileHeight", tile_h);
    tlayer_set_int(vm, self, "tileCount", new_frames);
    mark = nj_root_mark(vm);
    self = nj_root(vm, self);
    img = nj_root(vm, img);
    si_set_ref(vm, self, NJ_C_SITLAYER, "image", "L" NJ_C_IMAGE ";", img);
    if (new_frames < old_frames) {
        nj_s4 i, n = cols * rows;
        for (i = 0; i < n; i++) {
            nj_array_set_int(tiles, (nj_u4)i, 0);
        }
        si_set_ref(vm, self, NJ_C_SITLAYER, "animated", "[I", NULL);
    }
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_tlayer_paint)
{
    nj_ref self = NJ_THIS(args);
    nj_ref g = NJ_ARG_REF(args, 0);
    nj_ref img = si_ref(vm, self, NJ_C_SITLAYER, "image",
                        "L" NJ_C_IMAGE ";");
    nj_ref tiles = si_ref(vm, self, NJ_C_SITLAYER, "tiles", "[I");
    nj_s4 cols = tlayer_get_int(vm, self, "columns");
    nj_s4 rows = tlayer_get_int(vm, self, "rows");
    nj_s4 tw = tlayer_get_int(vm, self, "tileWidth");
    nj_s4 tile_h = tlayer_get_int(vm, self, "tileHeight");
    int iw = 0, ih = 0, per_row, c, r;
    nj_ref lay_vis;
    if (!g || !img || !tiles) return NJ_OK;
    lay_vis = NULL; (void)lay_vis;
    if (!tlayer_base_visible(vm, self)) return NJ_OK;
    if (!nj_midp_image_size(vm, img, &iw, &ih) || tw < 1 || tile_h < 1) return NJ_OK;
    per_row = iw / tw;
    if (per_row < 1) per_row = 1;
    for (r = 0; r < rows; r++) {
        for (c = 0; c < cols; c++) {
            int tile = nj_array_get_int(tiles, (nj_u4)(r * cols + c));
            int frame;
            nj_value a[9];
            if (tile < 0) {
                nj_ref anim = si_ref(vm, self, NJ_C_SITLAYER, "animated",
                                     "[I");
                nj_s4 n = -tile;
                if (!anim || n <= 0 ||
                    n >= (nj_s4)nj_array_length(anim)) continue;
                tile = nj_array_get_int(anim, (nj_u4)n);
            }
            if (tile <= 0) continue;
            frame = tile - 1;
            if (frame < 0 || frame >= per_row * (ih / tile_h)) continue;
            a[0].r = img;
            a[1].i = (frame % per_row) * tw;
            a[2].i = (frame / per_row) * tile_h;
            a[3].i = tw;
            a[4].i = tile_h;
            a[5].i = 0;
            a[6].i = tlayer_base_get(vm, self, NJ_F_L_X) + c * tw;
            a[7].i = tlayer_base_get(vm, self, NJ_F_L_Y) + r * tile_h;
            a[8].i = SIEMENS_ANCHOR_TOP_LEFT;
            if (nj_call(vm, g, NJ_C_GRAPHICS, "drawRegion",
                        "(L" NJ_C_IMAGE ";IIIIIIII)V", a, NULL) != NJ_OK) {
                return NJ_ERR;
            }
        }
    }
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* com.siemens.mp.media wrappers and vendor stubs                      */
/* ------------------------------------------------------------------ */
NJFN(siemens_mgr_create_str)
{
    nj_ref loc = NJ_ARG_REF(args, 0);
    nj_value a[1], rv;
    a[0].r = loc;
    rv.r = NULL;
    if (nj_call_static(vm, NJ_C_JMANAGER, "createPlayer",
                       "(Ljava/lang/String;)L" NJ_C_JPLAYER ";",
                       a, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    if (rv.r) {
        (void)nj_call(vm, rv.r, NJ_C_JPLAYER, "prefetch", "()V", NULL, NULL);
    }
    ret->r = rv.r;
    return NJ_OK;
}

NJFN(siemens_mgr_create_stream)
{
    nj_ref stream = NJ_ARG_REF(args, 0), type = NJ_ARG_REF(args, 1);
    nj_value a[2], rv;
    a[0].r = stream;
    a[1].r = type;
    rv.r = NULL;
    if (nj_call_static(vm, NJ_C_JMANAGER, "createPlayer",
                       "(Ljava/io/InputStream;Ljava/lang/String;)L"
                       NJ_C_JPLAYER ";", a, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    if (rv.r) {
        (void)nj_call(vm, rv.r, NJ_C_JPLAYER, "prefetch", "()V", NULL, NULL);
    }
    ret->r = rv.r;
    return NJ_OK;
}

NJFN(siemens_mgr_content_types)
{
    nj_value a[1], rv;
    a[0].r = NJ_ARG_REF(args, 0);
    rv.r = NULL;
    if (nj_call_static(vm, NJ_C_JMANAGER, "getSupportedContentTypes",
                       "(Ljava/lang/String;)[Ljava/lang/String;",
                       a, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    ret->r = rv.r;
    return NJ_OK;
}

NJFN(siemens_mgr_protocols)
{
    nj_value a[1], rv;
    a[0].r = NJ_ARG_REF(args, 0);
    rv.r = NULL;
    if (nj_call_static(vm, NJ_C_JMANAGER, "getSupportedProtocols",
                       "(Ljava/lang/String;)[Ljava/lang/String;",
                       a, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    ret->r = rv.r;
    return NJ_OK;
}

NJFN(siemens_mgr_play_tone)
{
    nj_value a[3];
    a[0].i = NJ_ARG_INT(args, 0);
    a[1].i = NJ_ARG_INT(args, 1);
    a[2].i = NJ_ARG_INT(args, 2);
    (void)nj_call_static(vm, NJ_C_JMANAGER, "playTone", "(III)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_player_add_listener_si)
{
    nj_ref self = NJ_THIS(args);
    nj_value a[1];
    a[0].r = NJ_ARG_REF(args, 0);
    (void)nj_call(vm, self, NJ_C_JPLAYER, "addPlayerListener",
                  "(Ljavax/microedition/media/PlayerListener;)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_player_remove_listener_si)
{
    nj_ref self = NJ_THIS(args);
    nj_value a[1];
    a[0].r = NJ_ARG_REF(args, 0);
    (void)nj_call(vm, self, NJ_C_JPLAYER, "removePlayerListener",
                  "(Ljavax/microedition/media/PlayerListener;)V", a, NULL);
    return nj_has_exception(vm) ? NJ_ERR : NJ_OK;
}

NJFN(siemens_controllable_get_control)
{
    nj_ref self = NJ_THIS(args);
    nj_value a[1], rv;
    a[0].r = NJ_ARG_REF(args, 0);
    rv.r = NULL;
    if (nj_call(vm, self, NJ_C_JPLAYER, "getControl",
                "(Ljava/lang/String;)Ljavax/microedition/media/Control;",
                a, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    ret->r = rv.r;
    return NJ_OK;
}

NJFN(siemens_controllable_get_controls)
{
    nj_ref self = NJ_THIS(args), old = NULL, arr;
    nj_value rv;
    nj_u4 n, i, mark;
    rv.r = NULL;
    if (nj_call(vm, self, NJ_C_JPLAYER, "getControls",
                "()[Ljavax/microedition/media/Control;",
                NULL, &rv) != NJ_OK) {
        return NJ_ERR;
    }
    if (!rv.r) {
        ret->r = NULL;
        return NJ_OK;
    }
    mark = nj_root_mark(vm);
    old = nj_root(vm, rv.r);
    n = nj_array_length(old);
    arr = nj_root(vm, nj_object_array_new(vm, NJ_C_SIPCTRL, n));
    if (!arr) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    for (i = 0; i < n; i++) {
        nj_array_set_ref(arr, i, nj_array_get_ref(old, i));
    }
    ret->r = arr;
    nj_root_release(vm, mark);
    return NJ_OK;
}

NJFN(siemens_push_list)
{
    nj_ref a = nj_object_array_new(vm, "java/lang/String", 0);
    if (!a) return NJ_ERR;
    ret->r = a;
    return NJ_OK;
}

/* Vendor classes referenced by a handful of MIDlets. */
NJFN(siemens_vod_sound_init) { (void)args; return NJ_OK; }
NJFN(siemens_vod_player_get_player)
{
    nj_ref o = nj_object_new(vm, NJ_C_SIVODSPL);
    if (!o) return NJ_ERR;
    ret->r = o;
    return NJ_OK;
}
NJFN(siemens_vod_player_get_track)
{
    nj_ref o = nj_object_new(vm, NJ_C_SIVODTRK);
    if (!o) return NJ_ERR;
    ret->r = o;
    return NJ_OK;
}
NJFN(siemens_vod_player_dispose_track)
{
    /* Our SoundTrack is a plain value holder, so there is no native media
     * handle to release.  Accepting the call keeps games that explicitly
     * dispose their tracks running. */
    (void)args;
    (void)ret;
    return NJ_OK;
}
NJFN(siemens_vod_track_init) { (void)args; return NJ_OK; }
NJFN(siemens_vod_track_play_default)
{
    si_set_int(vm, NJ_THIS(args), NJ_C_SIVODTRK, "state", 1);
    return NJ_OK;
}
NJFN(siemens_vod_track_get_sound)
{
    ret->r = si_ref(vm, NJ_THIS(args), NJ_C_SIVODTRK, "sound",
                    "L" NJ_C_SIVODSND ";");
    return NJ_OK;
}
NJFN(siemens_vod_track_get_state)
{
    ret->i = si_int(vm, NJ_THIS(args), NJ_C_SIVODTRK, "state");
    return NJ_OK;
}
NJFN(siemens_vod_track_play)
{
    si_set_int(vm, NJ_THIS(args), NJ_C_SIVODTRK, "state", 1);
    return NJ_OK;
}
NJFN(siemens_vod_track_stop)
{
    si_set_int(vm, NJ_THIS(args), NJ_C_SIVODTRK, "state", 0);
    return NJ_OK;
}
NJFN(siemens_vod_track_set_sound)
{
    si_set_ref(vm, NJ_THIS(args), NJ_C_SIVODTRK, "sound",
               "L" NJ_C_SIVODSND ";", NJ_ARG_REF(args, 0));
    return NJ_OK;
}
NJFN(siemens_vod_track_remove_sound)
{
    si_set_ref(vm, NJ_THIS(args), NJ_C_SIVODTRK, "sound",
               "L" NJ_C_SIVODSND ";", NULL);
    return NJ_OK;
}
NJFN(siemens_vod_track_set_volume)
{
    si_set_int(vm, NJ_THIS(args), NJ_C_SIVODTRK, "volume", NJ_ARG_INT(args, 0));
    return NJ_OK;
}
NJFN(siemens_vod_dc_init) { (void)args; return NJ_OK; }
NJFN(siemens_vod_dc_get_default)
{
    nj_field *f = nj_field_lookup(vm, NJ_C_SIVODDC, "_nj_instance",
                                  "L" NJ_C_SIVODDC ";", 1);
    nj_ref inst = f ? nj_field_read_ref(vm, NULL, f) : NULL;

    if (!inst) {
        inst = nj_object_new(vm, NJ_C_SIVODDC);
        if (!inst) return nj_throw_oom(vm);
        (void)nj_call_special(vm, inst, NJ_C_SIVODDC, "<init>", "()V",
                              NULL, NULL);
        if (f) nj_field_write_ref(vm, NULL, f, inst);
    }
    ret->r = inst;
    return NJ_OK;
}
NJFN(siemens_vod_dc_noop) { (void)args; return NJ_OK; }
NJFN(siemens_vod_dc_get_device_state)
{
    nj_s4 d = NJ_ARG_INT(args, 0);
    switch (d) {
    case 1: /* BATTERY */
    case 2: /* FIELD_INTENSITY */
        ret->i = 100;
        return NJ_OK;
    case 3: /* KEY_STATE */
        ret->i = 0;
        return NJ_OK;
    default:
        return nj_throw(vm, "java/lang/IllegalStateException",
                        "Invalid device No for getDeviceState");
    }
}
NJFN(siemens_vod_dc_false)
{
    (void)args;
    ret->i = 0;
    return NJ_OK;
}
NJFN(siemens_vod_dc_set_active)
{
    nj_s4 d = NJ_ARG_INT(args, 0);
    nj_s4 active = NJ_ARG_INT(args, 1) != 0;
    switch (d) {
    case 4: /* VIBRATION */
        if (vm->port && vm->port->vibrate) {
            vm->port->vibrate(vm->port->ud, active ? 2000 : 0);
        }
        ret->i = 1;
        return NJ_OK;
    case 5: /* BACK_LIGHT */
    case 6: /* EIGHT_DIRECTIONS */
        ret->i = 1;
        return NJ_OK;
    default:
        return nj_throw(vm, "java/lang/IllegalStateException",
                        "Invalid device No for setDeviceActive");
    }
}
NJFN(siemens_mot_vibrate)
{
    (void)args;
    (void)ret;
    return NJ_OK;
}
NJFN(siemens_mot_vibrator_off)
{
    (void)args;
    (void)ret;
    return NJ_OK;
}
NJFN(siemens_samsung_aud_init) { (void)args; return NJ_OK; }
NJFN(siemens_samsung_aud_play) { (void)args; return NJ_OK; }
NJFN(siemens_samsung_aud_supported) { (void)args; ret->i = 1; return NJ_OK; }
NJFN(siemens_samsung_aud_noop) { (void)args; return NJ_OK; }
NJFN(siemens_samsung_aud_running) { (void)args; ret->i = 0; return NJ_OK; }

NJFN(siemens_media_exc_init)
{
    (void)nj_call_special(vm, NJ_THIS(args), "java/lang/Exception", "<init>",
                          "()V", NULL, NULL);
    return NJ_OK;
}

NJFN(siemens_media_exc_init_str)
{
    nj_value a[1];

    a[0].r = NJ_ARG_REF(args, 0);
    (void)nj_call_special(vm, NJ_THIS(args), "java/lang/Exception", "<init>",
                          "(Ljava/lang/String;)V", a, NULL);
    return NJ_OK;
}

NJFN(siemens_media_exc_init_exc)
{
    (void)nj_call_special(vm, NJ_THIS(args), "java/lang/Exception", "<init>",
                          "()V", NULL, NULL);
    return NJ_OK;
}


/* ------------------------------------------------------------------ */
/* Class and native tables                                             */
/* ------------------------------------------------------------------ */
#define M(name, desc, flags) { name, desc, flags }

static const nj_builtin_field layer_fields[] = {
    { "x",      "I", 0 },
    { "y",      "I", 0 },
    { "width",  "I", 0 },
    { "height", "I", 0 },
    { "visible", "Z", 0 }
};

static const nj_builtin_method layer_methods[] = {
    M("<init>",      "(II)V", NJ_ACC_PUBLIC),
    M("<init>",      "(L" NJ_C_IMAGE ";)V", NJ_ACC_PUBLIC),
    M("setPosition", "(II)V", NJ_ACC_PUBLIC),
    M("move",        "(II)V", NJ_ACC_PUBLIC),
    M("getX",        "()I",   NJ_ACC_PUBLIC),
    M("getY",        "()I",   NJ_ACC_PUBLIC),
    M("getWidth",    "()I",   NJ_ACC_PUBLIC),
    M("getHeight",   "()I",   NJ_ACC_PUBLIC),
    M("setVisible",  "(Z)V",  NJ_ACC_PUBLIC),
    M("isVisible",   "()Z",   NJ_ACC_PUBLIC),
    M("setWidth",    "(I)V",  NJ_ACC_PUBLIC),
    M("setHeight",   "(I)V",  NJ_ACC_PUBLIC),
    M("paint",       "(L" NJ_C_GRAPHICS ";)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field lm_fields[] = {
    { "layers",     "L" NJ_C_VECTOR ";", 0 },
    { "viewX",      "I", 0 },
    { "viewY",      "I", 0 },
    { "viewWidth",  "I", 0 },
    { "viewHeight", "I", 0 }
};

static const nj_builtin_method lm_methods[] = {
    M("<init>",      "()V", NJ_ACC_PUBLIC),
    M("append",      "(L" NJ_C_SILAYER ";)V", NJ_ACC_PUBLIC),
    M("insert",      "(L" NJ_C_SILAYER ";I)V", NJ_ACC_PUBLIC),
    M("getLayerAt",  "(I)L" NJ_C_SILAYER ";", NJ_ACC_PUBLIC),
    M("getSize",     "()I", NJ_ACC_PUBLIC),
    M("remove",      "(L" NJ_C_SILAYER ";)V", NJ_ACC_PUBLIC),
    M("paint",       "(L" NJ_C_GRAPHICS ";II)V", NJ_ACC_PUBLIC),
    M("setViewWindow", "(IIII)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field sprite_fields[] = {
    { "sourceImage",   "L" NJ_C_IMAGE ";", 0 },
    { "numberFrames",  "I", 0 },
    { "srcFrameWidth",  "I", 0 },
    { "srcFrameHeight", "I", 0 },
    { "sequenceIndex", "I", 0 },
    { "collisionRectX", "I", 0 },
    { "collisionRectY", "I", 0 },
    { "collisionRectWidth", "I", 0 },
    { "collisionRectHeight", "I", 0 }
};

static const nj_builtin_method sprite_methods[] = {
    M("<init>",   "(L" NJ_C_IMAGE ";)V", NJ_ACC_PUBLIC),
    M("<init>",   "(L" NJ_C_IMAGE ";II)V", NJ_ACC_PUBLIC),
    M("<init>",   "(L" NJ_C_SISPRITE ";)V", NJ_ACC_PUBLIC),
    M("setCollisionRectangle", "(IIII)V", NJ_ACC_PUBLIC),
    M("collidesWith", "(L" NJ_C_SISPRITE ";Z)Z", NJ_ACC_PUBLIC),
    M("setImage", "(L" NJ_C_IMAGE ";II)V", NJ_ACC_PUBLIC),
    M("setFrame", "(I)V", NJ_ACC_PUBLIC),
    M("getFrame", "()I",  NJ_ACC_PUBLIC),
    M("getRawFrameCount", "()I", NJ_ACC_PUBLIC),
    M("getFrameSequenceLength", "()I", NJ_ACC_PUBLIC),
    M("nextFrame", "()V", NJ_ACC_PUBLIC),
    M("prevFrame", "()V", NJ_ACC_PUBLIC),
    M("paint",     "(L" NJ_C_GRAPHICS ";)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field ximg_fields[] = {
    { "image", "L" NJ_C_IMAGE ";", 0 }
};

static const nj_builtin_method ximg_methods[] = {
    M("<init>",       "(L" NJ_C_IMAGE ";)V", NJ_ACC_PUBLIC),
    M("blitToScreen", "(II)V", NJ_ACC_PUBLIC),
    M("clear",        "(B)V",  NJ_ACC_PUBLIC),
    M("getImage",     "()L" NJ_C_IMAGE ";", NJ_ACC_PUBLIC),
    M("getPixel",     "(II)I", NJ_ACC_PUBLIC),
    M("setPixel",     "(IIB)V", NJ_ACC_PUBLIC),
    M("getPixelBytes", "([BIIII)V", NJ_ACC_PUBLIC),
    M("setPixels",     "([BIIII)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method light_methods[] = {
    M("setLightOn",  "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("setLightOff", "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method vibrator_methods[] = {
    M("<init>",          "()V", NJ_ACC_PUBLIC),
    M("triggerVibrator", "(I)V", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("startVibrator",   "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("stopVibrator",    "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method sound_methods[] = {
    M("<init>",   "()V", NJ_ACC_PUBLIC),
    M("playTone", "(II)V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_field melody_fields[] = {
    { "data",   "[B", 0 },
    { "player", "Ljavax/microedition/media/Player;", 0 },
    { "current", "Ljavax/microedition/media/Player;", NJ_ACC_STATIC }
};

static const nj_builtin_method melody_methods[] = {
    M("<init>",    "()V", NJ_ACC_PUBLIC),
    M("<init>",    "([B)V", NJ_ACC_PUBLIC),
    M("play",      "()V", NJ_ACC_PUBLIC),
    M("stop",      "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

#define SI_MCOMP_CONSTANTS(X) \
    X(MAX_NOTES, "S", 32767) \
    X(TONE_C0, "I", 0) X(TONE_CIS0, "I", 1) X(TONE_D0, "I", 2) \
    X(TONE_DIS0, "I", 3) X(TONE_E0, "I", 4) X(TONE_F0, "I", 5) \
    X(TONE_FIS0, "I", 6) X(TONE_G0, "I", 7) X(TONE_GIS0, "I", 8) \
    X(TONE_A0, "I", 9) X(TONE_AIS0, "I", 10) X(TONE_H0, "I", 11) \
    X(TONE_C1, "I", 12) X(TONE_CIS1, "I", 13) X(TONE_D1, "I", 14) \
    X(TONE_DIS1, "I", 15) X(TONE_E1, "I", 16) X(TONE_F1, "I", 17) \
    X(TONE_FIS1, "I", 18) X(TONE_G1, "I", 19) X(TONE_GIS1, "I", 20) \
    X(TONE_A1, "I", 21) X(TONE_AIS1, "I", 22) X(TONE_H1, "I", 23) \
    X(TONE_C2, "I", 24) X(TONE_CIS2, "I", 25) X(TONE_D2, "I", 26) \
    X(TONE_DIS2, "I", 27) X(TONE_E2, "I", 28) X(TONE_F2, "I", 29) \
    X(TONE_FIS2, "I", 30) X(TONE_G2, "I", 31) X(TONE_GIS2, "I", 32) \
    X(TONE_A2, "I", 33) X(TONE_AIS2, "I", 34) X(TONE_H2, "I", 35) \
    X(TONE_C3, "I", 36) X(TONE_CIS3, "I", 37) X(TONE_D3, "I", 38) \
    X(TONE_DIS3, "I", 39) X(TONE_E3, "I", 40) X(TONE_F3, "I", 41) \
    X(TONE_FIS3, "I", 42) X(TONE_G3, "I", 43) X(TONE_GIS3, "I", 44) \
    X(TONE_A3, "I", 45) X(TONE_AIS3, "I", 46) X(TONE_H3, "I", 47) \
    X(TONE_C4, "I", 48) X(TONE_CIS4, "I", 49) X(TONE_D4, "I", 50) \
    X(TONE_DIS4, "I", 51) X(TONE_E4, "I", 52) X(TONE_F4, "I", 53) \
    X(TONE_FIS4, "I", 54) X(TONE_G4, "I", 55) X(TONE_GIS4, "I", 56) \
    X(TONE_A4, "I", 57) X(TONE_PAUSE, "I", 58) X(NO_TONE, "I", 59) \
    X(TONE_STOP, "I", 60) X(TONE_REPEAT, "I", 61) \
    X(TONE_REPEV, "I", 62) X(TONE_REPON, "I", 63) \
    X(TONE_MARK, "I", 64) X(TONE_REPEAT_MARK, "I", 65) \
    X(TONE_REPEV_MARK, "I", 66) X(TONE_REPON_MARK, "I", 67) \
    X(TONELENGTH_1_1, "I", 0) X(TONELENGTH_1_2, "I", 1) \
    X(TONELENGTH_1_4, "I", 2) X(TONELENGTH_1_8, "I", 3) \
    X(TONELENGTH_1_16, "I", 4) X(TONELENGTH_1_32, "I", 5) \
    X(TONELENGTH_1_64, "I", 6) X(TONELENGTH_DOTTED_1_1, "I", 7) \
    X(TONELENGTH_DOTTED_1_2, "I", 8) \
    X(TONELENGTH_DOTTED_1_4, "I", 9) \
    X(TONELENGTH_DOTTED_1_8, "I", 10) \
    X(TONELENGTH_DOTTED_1_16, "I", 11) \
    X(TONELENGTH_DOTTED_1_32, "I", 12) \
    X(TONELENGTH_DOTTED_1_64, "I", 13) \
    X(BPM, "I", 60)

#define SI_MCOMP_FIELD(n, d, v) \
    { #n, d, NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },

static const nj_builtin_field mcomp_fields[] = {
    SI_MCOMP_CONSTANTS(SI_MCOMP_FIELD)
    { "song", "Lcom/siemens/mp/game/Melody;", 0 },
    { "bpm", "I", NJ_ACC_PUBLIC },
    { "len", "I", NJ_ACC_PUBLIC },
    { "count", "I", 0 },
    { "curTick", "I", 0 },
    { "notes", "[I", 0 },
    { "ticks", "[I", 0 }
};

static const struct {
    const char *name;
    const char *desc;
    int value;
} si_mcomp_constants[] = {
#define SI_MCOMP_VALUE(n, d, v) { #n, d, v },
    SI_MCOMP_CONSTANTS(SI_MCOMP_VALUE)
#undef SI_MCOMP_VALUE
};

static const nj_builtin_method mcomp_methods[] = {
    M("<init>",       "()V", NJ_ACC_PUBLIC),
    M("getMelody",    "()Lcom/siemens/mp/game/Melody;", NJ_ACC_PUBLIC),
    M("appendNote",   "(II)V", NJ_ACC_PUBLIC),
    M("setBPM",       "(I)V", NJ_ACC_PUBLIC),
    M("resetMelody",  "()V", NJ_ACC_PUBLIC),
    M("length",       "()I", NJ_ACC_PUBLIC),
    M("maxLength",    "()I", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_field gobj_fields[] = {
    { "visible", "Z", 0 }
};

static const nj_builtin_method gobj_methods[] = {
    M("<init>",    "()V", NJ_ACC_PUBLIC),
    M("setVisible", "(Z)V", NJ_ACC_PUBLIC),
    M("getVisible", "()Z", NJ_ACC_PUBLIC),
    M("paint",     "(L" NJ_C_GRAPHICS ";II)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field gom_fields[] = {
    { "objects", "L" NJ_C_VECTOR ";", 0 }
};

static const nj_builtin_method gom_methods[] = {
    M("<init>",       "()V", NJ_ACC_PUBLIC),
    M("addObject",    "(Lcom/siemens/mp/game/GraphicObject;)V", NJ_ACC_PUBLIC),
    M("insertObject", "(Lcom/siemens/mp/game/GraphicObject;I)V", NJ_ACC_PUBLIC),
    M("deleteObject", "(Lcom/siemens/mp/game/GraphicObject;)V", NJ_ACC_PUBLIC),
    M("deleteObject", "(I)V", NJ_ACC_PUBLIC),
    M("getObjectAt",  "(I)Lcom/siemens/mp/game/GraphicObject;", NJ_ACC_PUBLIC),
    M("getObjectPosition", "(Lcom/siemens/mp/game/GraphicObject;)I",
      NJ_ACC_PUBLIC),
    M("createTextureBits", "(II[B)[B", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("paint", "(L" NJ_C_SIXIMG ";II)V", NJ_ACC_PUBLIC),
    M("paint", "(L" NJ_C_IMAGE ";II)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field gsprite_fields[] = {
    { "frames",    "[Ljavax/microedition/lcdui/Image;", 0 },
    { "numFrames", "I", 0 },
    { "frame",     "I", 0 },
    { "x",         "I", 0 },
    { "y",         "I", 0 },
    { "collX",     "I", 0 },
    { "collY",     "I", 0 },
    { "collW",     "I", 0 },
    { "collH",     "I", 0 }
};

static const nj_builtin_method gsprite_methods[] = {
    M("<init>", "([BIII[BII)V", NJ_ACC_PUBLIC),
    M("<init>", "(L" NJ_C_IMAGE ";L" NJ_C_IMAGE ";I)V", NJ_ACC_PUBLIC),
    M("<init>", "(L" NJ_C_SIXIMG ";L" NJ_C_SIXIMG ";I)V", NJ_ACC_PUBLIC),
    M("setPosition", "(II)V", NJ_ACC_PUBLIC),
    M("getXPosition", "()I", NJ_ACC_PUBLIC),
    M("getYPosition", "()I", NJ_ACC_PUBLIC),
    M("setCollisionRectangle", "(IIII)V", NJ_ACC_PUBLIC),
    M("setFrame", "(I)V", NJ_ACC_PUBLIC),
    M("getFrame", "()I", NJ_ACC_PUBLIC),
    M("isCollidingWith", "(Lcom/siemens/mp/game/Sprite;)Z", NJ_ACC_PUBLIC),
    M("isCollidingWithPos", "(II)Z", NJ_ACC_PUBLIC),
    M("paint", "(L" NJ_C_GRAPHICS ";II)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field tbg_fields[] = {
    { "pixels",        "[Ljavax/microedition/lcdui/Image;", 0 },
    { "map",           "[B", 0 },
    { "widthInTiles",  "I", 0 },
    { "heightInTiles", "I", 0 },
    { "posx",          "I", 0 },
    { "posy",          "I", 0 }
};

static const nj_builtin_method tbg_methods[] = {
    M("<init>", "([B[B[BII)V", NJ_ACC_PUBLIC),
    M("<init>", "(L" NJ_C_IMAGE ";L" NJ_C_IMAGE ";[BII)V", NJ_ACC_PUBLIC),
    M("<init>", "(L" NJ_C_SIXIMG ";L" NJ_C_SIXIMG ";[BII)V", NJ_ACC_PUBLIC),
    M("setPositionInMap", "(II)V", NJ_ACC_PUBLIC),
    M("paint", "(L" NJ_C_GRAPHICS ";II)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method uiimage_methods[] = {
    M("createRGBImage", "([BIII)L" NJ_C_IMAGE ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("createImageFromBitmap", "([BII)L" NJ_C_IMAGE ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("createTransparentImageFromBitmap", "([BII)L" NJ_C_IMAGE ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("createImageWithoutScaling", "(Ljava/lang/String;)L" NJ_C_IMAGE ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("mirrorImageHorizontally", "(L" NJ_C_IMAGE ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("mirrorImageVertically", "(L" NJ_C_IMAGE ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("getNativeImage",
      "(Lcom/siemens/mp/ui/Image;)Ljavax/microedition/lcdui/Image;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_field sfile_fields[] = {
    { "INSIDE_STORAGE_PATH", "I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "OUTSIDE_STORAGE_PATH", "I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "STORAGE_DRIVE", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};

static const nj_builtin_method sfile_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("open", "(Ljava/lang/String;)I", NJ_ACC_PUBLIC),
    M("close", "(I)I", NJ_ACC_PUBLIC),
    M("read", "(I[BII)I", NJ_ACC_PUBLIC),
    M("write", "(I[BII)I", NJ_ACC_PUBLIC),
    M("length", "(I)I", NJ_ACC_PUBLIC),
    M("seek", "(II)I", NJ_ACC_PUBLIC),
    M("exists", "(Ljava/lang/String;)I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("delete", "(Ljava/lang/String;)I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("rename", "(Ljava/lang/String;Ljava/lang/String;)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("spaceAvailable", "()I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("isDirectory", "(Ljava/lang/String;)Z", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("list", "(Ljava/lang/String;)[Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("buildPath", "(Ljava/lang/String;)Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("checkFileName", "(Ljava/lang/String;)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("copy", "(Ljava/lang/String;Ljava/lang/String;)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("debugWrite", "(Ljava/lang/String;Ljava/lang/String;)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("truncate", "(II)V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_field conn_fields[] = {
    { "address", "Ljava/lang/String;", 0 },
    { "listener", "Lcom/siemens/mp/io/ConnectionListener;", NJ_ACC_STATIC }
};

static const nj_builtin_method conn_methods[] = {
    M("<init>", "(Ljava/lang/String;)V", NJ_ACC_PUBLIC),
    M("send", "([B)V", NJ_ACC_PUBLIC),
    M("setListener", "(Lcom/siemens/mp/io/ConnectionListener;)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("getListener", "()Lcom/siemens/mp/io/ConnectionListener;",
      NJ_ACC_PUBLIC)
};

static const nj_builtin_method connlistener_methods[] = {
    M("receiveData", "([B)V", NJ_ACC_ABSTRACT)
};

static const nj_builtin_method sms_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("send", "(Ljava/lang/String;Ljava/lang/String;)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("send", "(Ljava/lang/String;[B)I",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method cgc_methods[] = {
    M("<init>", "(Z)V", NJ_ACC_PUBLIC),
    M("flushGraphics", "()V", NJ_ACC_PUBLIC),
    M("keyPressed", "(I)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field tlayer_fields[] = {
    { "image",      "L" NJ_C_IMAGE ";", 0 },
    { "tiles",      "[I", 0 },
    { "tileWidth",  "I", 0 },
    { "tileHeight", "I", 0 },
    { "columns",    "I", 0 },
    { "rows",       "I", 0 },
    { "tileCount",  "I", 0 },
    { "animated",   "[I", 0 }
};

static const nj_builtin_method tlayer_methods[] = {
    M("<init>", "(IIL" NJ_C_IMAGE ";II)V", NJ_ACC_PUBLIC),
    M("setCell", "(III)V", NJ_ACC_PUBLIC),
    M("getCell", "(II)I", NJ_ACC_PUBLIC),
    M("fillCells", "(IIIII)V", NJ_ACC_PUBLIC),
    M("getColumns", "()I", NJ_ACC_PUBLIC),
    M("getRows", "()I", NJ_ACC_PUBLIC),
    M("getCellWidth", "()I", NJ_ACC_PUBLIC | NJ_ACC_FINAL),
    M("getCellHeight", "()I", NJ_ACC_PUBLIC | NJ_ACC_FINAL),
    M("createAnimatedTile", "(I)I", NJ_ACC_PUBLIC),
    M("setAnimatedTile", "(II)V", NJ_ACC_PUBLIC),
    M("getAnimatedTile", "(I)I", NJ_ACC_PUBLIC),
    M("setStaticTileSet", "(L" NJ_C_IMAGE ";II)V", NJ_ACC_PUBLIC),
    M("paint", "(L" NJ_C_GRAPHICS ";)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method smgr_methods[] = {
    M("createPlayer", "(Ljava/lang/String;)Lcom/siemens/mp/media/Player;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("createPlayer",
      "(Ljava/io/InputStream;Ljava/lang/String;)Lcom/siemens/mp/media/Player;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("getSupportedContentTypes",
      "(Ljava/lang/String;)[Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("getSupportedProtocols",
      "(Ljava/lang/String;)[Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("playTone", "(III)V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method splayer_methods[] = {
    M("realize", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("prefetch", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("start", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("stop", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("deallocate", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("close", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("setLoopCount", "(I)V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("addPlayerListener", "(Lcom/siemens/mp/media/PlayerListener;)V",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("removePlayerListener", "(Lcom/siemens/mp/media/PlayerListener;)V",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getState", "()I", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getDuration", "()J", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getMediaTime", "()J", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("setMediaTime", "(J)J", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getControl", "(Ljava/lang/String;)Ljavax/microedition/media/Control;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getControls", "()[Ljavax/microedition/media/Control;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getControl", "(Ljava/lang/String;)Lcom/siemens/mp/media/Control;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getControls", "()[Lcom/siemens/mp/media/Control;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getContentType", "()Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("getTimeBase", "()Ljavax/microedition/media/TimeBase;",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("setTimeBase", "(Ljavax/microedition/media/TimeBase;)V",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

static const nj_builtin_method scontrollable_methods[] = {
    M("getControl", "(Ljava/lang/String;)Lcom/siemens/mp/media/Control;",
      NJ_ACC_ABSTRACT),
    M("getControls", "()[Lcom/siemens/mp/media/Control;", NJ_ACC_ABSTRACT)
};

static const nj_builtin_field splisten_fields[] = {
    { "BUFFERING_STARTED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "BUFFERING_STOPPED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "CLOSED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "DEVICE_AVAILABLE", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "DEVICE_UNAVAILABLE", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "DURATION_UPDATED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "END_OF_MEDIA", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "ERROR", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "RECORD_ERROR", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "RECORD_STARTED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "RECORD_STOPPED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "SIZE_CHANGED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "STARTED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "STOPPED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "STOPPED_AT_TIME", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "VOLUME_CHANGED", "Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};

static const nj_builtin_method splisten_methods[] = {
    M("playerUpdate",
      "(Lcom/siemens/mp/media/Player;Ljava/lang/String;Ljava/lang/Object;)V",
      NJ_ACC_ABSTRACT)
};

static const nj_builtin_method smexc_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("<init>", "(Ljava/lang/String;)V", NJ_ACC_PUBLIC),
    M("<init>", "(Ljava/lang/Exception;)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method snotallow_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("<init>", "(Ljava/lang/String;)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method svol_methods[] = {
    M("setLevel", "(I)I", NJ_ACC_ABSTRACT),
    M("getLevel", "()I", NJ_ACC_ABSTRACT),
    M("setMute", "(Z)V", NJ_ACC_ABSTRACT),
    M("isMuted", "()Z", NJ_ACC_ABSTRACT)
};

static const nj_builtin_method sdebug_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("breakpoint", "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method snmem_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method sstrconv_methods[] = {
    M("Unicode2GSM", "(Ljava/lang/String;)[B",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method spush_methods[] = {
    M("listConnections", "(Z)[Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method svodsnd_methods[] = {
    M("<init>", "(Ljava/lang/String;)V", NJ_ACC_PUBLIC),
    M("<init>", "([B)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method svodspl_methods[] = {
    M("getPlayer", "()Lcom/vodafone/v10/sound/SoundPlayer;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("getTrack", "()Lcom/vodafone/v10/sound/SoundTrack;", NJ_ACC_PUBLIC),
    M("getTrack",
      "(I)Lcom/vodafone/v10/sound/SoundTrack;", NJ_ACC_PUBLIC),
    M("disposeTrack",
      "(Lcom/vodafone/v10/sound/SoundTrack;)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field svodtrk_fields[] = {
    { "sound", "Lcom/vodafone/v10/sound/Sound;", 0 },
    { "state", "I", 0 },
    { "volume", "I", 0 }
};

static const nj_builtin_method svodtrk_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("<init>", "(I)V", NJ_ACC_PUBLIC),
    M("getSound", "()Lcom/vodafone/v10/sound/Sound;", NJ_ACC_PUBLIC),
    M("getState", "()I", NJ_ACC_PUBLIC),
    M("play", "()V", NJ_ACC_PUBLIC),
    M("play", "(I)V", NJ_ACC_PUBLIC),
    M("stop", "()V", NJ_ACC_PUBLIC),
    M("removeSound", "()V", NJ_ACC_PUBLIC),
    M("setSound", "(Lcom/vodafone/v10/sound/Sound;)V", NJ_ACC_PUBLIC),
    M("setVolume", "(I)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field svoddc_fields[] = {
    { "BATTERY", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "FIELD_INTENSITY", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "KEY_STATE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "VIBRATION", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "BACK_LIGHT", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "EIGHT_DIRECTIONS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "_nj_instance", "L" NJ_C_SIVODDC ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC }
};

static const nj_builtin_method svoddc_methods[] = {
    M("<init>", "()V", NJ_ACC_PUBLIC),
    M("getDefaultDeviceControl", "()L" NJ_C_SIVODDC ";",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("setMailListener", "(L" NJ_C_SIVODML ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("setRingStateListener", "(L" NJ_C_SIVODRSL ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("setScheduledAlarmListener", "(L" NJ_C_SIVODSAL ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("setTelephonyListener", "(L" NJ_C_SIVODTL ";)V",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("blink", "(III)V", NJ_ACC_PUBLIC),
    M("getDeviceState", "(I)I", NJ_ACC_PUBLIC),
    M("getKeyRepeatState", "(I)Z", NJ_ACC_PUBLIC),
    M("isDeviceActive", "(I)Z", NJ_ACC_PUBLIC),
    M("setDeviceActive", "(IZ)Z", NJ_ACC_PUBLIC),
    M("setKeyRepeatState", "(IZ)Z", NJ_ACC_PUBLIC)
};

static const nj_builtin_field svodml_fields[] = {
    { "SMS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "MMS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "CBS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "WEB", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};
static const nj_builtin_method svodml_methods[] = {
    M("received", "(I)V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};
static const nj_builtin_method svodrsl_methods[] = {
    M("ringStarted", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("ringStopped", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};
static const nj_builtin_method svodsal_methods[] = {
    M("notice", "(Ljava/lang/String;)V",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};
static const nj_builtin_method svodtl_methods[] = {
    M("ring", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("hungup", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

static const nj_builtin_method smotvib_methods[] = {
    M("vibrateFor", "(I)V", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("vibratorOff", "()V", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method ssamaud_methods[] = {
    M("<init>", "(ILjava/lang/String;)V", NJ_ACC_PUBLIC),
    M("<init>", "(I[BII)V", NJ_ACC_PUBLIC),
    M("play", "(II)V", NJ_ACC_PUBLIC),
    M("isSupported", "()Z", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("pause", "()V", NJ_ACC_PUBLIC),
    M("resume", "()V", NJ_ACC_PUBLIC),
    M("stop", "()V", NJ_ACC_PUBLIC),
    M("isRunning", "()Z", NJ_ACC_PUBLIC),
    M("close", "()V", NJ_ACC_PUBLIC)
};

static const nj_builtin_field ssamaud_fields[] = {
    { "TYPE_MMF",  "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "TYPE_MP3",  "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "TYPE_MIDI", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "formatMIMEType", "[Ljava/lang/String;",
      NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};

const nj_builtin_class nj_lib_siemens_classes[] = {
    { NJ_C_SILAYER, "java/lang/Object", NJ_ACC_PUBLIC,
      layer_fields,
      (nj_u2)(sizeof(layer_fields) / sizeof(layer_fields[0])),
      layer_methods,
      (nj_u2)(sizeof(layer_methods) / sizeof(layer_methods[0])) },
    { NJ_C_SILMGR, "java/lang/Object", NJ_ACC_PUBLIC,
      lm_fields,
      (nj_u2)(sizeof(lm_fields) / sizeof(lm_fields[0])),
      lm_methods,
      (nj_u2)(sizeof(lm_methods) / sizeof(lm_methods[0])) },
    { NJ_C_SISPRITE, NJ_C_SILAYER, NJ_ACC_PUBLIC,
      sprite_fields,
      (nj_u2)(sizeof(sprite_fields) / sizeof(sprite_fields[0])),
      sprite_methods,
      (nj_u2)(sizeof(sprite_methods) / sizeof(sprite_methods[0])) },
    { NJ_C_SINMEM, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u,
      snmem_methods,
      (nj_u2)(sizeof(snmem_methods) / sizeof(snmem_methods[0])) },
    { NJ_C_SIXIMG, NJ_C_SINMEM, NJ_ACC_PUBLIC,
      ximg_fields,
      (nj_u2)(sizeof(ximg_fields) / sizeof(ximg_fields[0])),
      ximg_methods,
      (nj_u2)(sizeof(ximg_methods) / sizeof(ximg_methods[0])) },
    { NJ_C_SILIGHT, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u,
      light_methods,
      (nj_u2)(sizeof(light_methods) / sizeof(light_methods[0])) },
    { NJ_C_SIVIB, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, vibrator_methods,
      (nj_u2)(sizeof(vibrator_methods) / sizeof(vibrator_methods[0])) },
    { NJ_C_SISOUND, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, sound_methods,
      (nj_u2)(sizeof(sound_methods) / sizeof(sound_methods[0])) },
    { NJ_C_SIMELODY, NJ_C_SINMEM, NJ_ACC_PUBLIC,
      melody_fields,
      (nj_u2)(sizeof(melody_fields) / sizeof(melody_fields[0])),
      melody_methods,
      (nj_u2)(sizeof(melody_methods) / sizeof(melody_methods[0])) },
    { NJ_C_SIMCOMP, "java/lang/Object", NJ_ACC_PUBLIC,
      mcomp_fields,
      (nj_u2)(sizeof(mcomp_fields) / sizeof(mcomp_fields[0])),
      mcomp_methods,
      (nj_u2)(sizeof(mcomp_methods) / sizeof(mcomp_methods[0])) },
    { NJ_C_SIGOBJ, NJ_C_SINMEM, NJ_ACC_PUBLIC,
      gobj_fields,
      (nj_u2)(sizeof(gobj_fields) / sizeof(gobj_fields[0])),
      gobj_methods,
      (nj_u2)(sizeof(gobj_methods) / sizeof(gobj_methods[0])) },
    { NJ_C_SIGOMGR, NJ_C_SINMEM, NJ_ACC_PUBLIC,
      gom_fields,
      (nj_u2)(sizeof(gom_fields) / sizeof(gom_fields[0])),
      gom_methods,
      (nj_u2)(sizeof(gom_methods) / sizeof(gom_methods[0])) },
    { NJ_C_SISPRITE2, NJ_C_SIGOBJ, NJ_ACC_PUBLIC,
      gsprite_fields,
      (nj_u2)(sizeof(gsprite_fields) / sizeof(gsprite_fields[0])),
      gsprite_methods,
      (nj_u2)(sizeof(gsprite_methods) / sizeof(gsprite_methods[0])) },
    { NJ_C_SITBG, NJ_C_SIGOBJ, NJ_ACC_PUBLIC,
      tbg_fields,
      (nj_u2)(sizeof(tbg_fields) / sizeof(tbg_fields[0])),
      tbg_methods,
      (nj_u2)(sizeof(tbg_methods) / sizeof(tbg_methods[0])) },
    { NJ_C_SIUI, NJ_C_IMAGE, NJ_ACC_PUBLIC,
      NULL, 0u, uiimage_methods,
      (nj_u2)(sizeof(uiimage_methods) / sizeof(uiimage_methods[0])) },
    { NJ_C_SIFILE, "java/lang/Object", NJ_ACC_PUBLIC,
      sfile_fields,
      (nj_u2)(sizeof(sfile_fields) / sizeof(sfile_fields[0])),
      sfile_methods,
      (nj_u2)(sizeof(sfile_methods) / sizeof(sfile_methods[0])) },
    { NJ_C_SISMSCONN, "java/lang/Object", NJ_ACC_PUBLIC,
      conn_fields,
      (nj_u2)(sizeof(conn_fields) / sizeof(conn_fields[0])),
      conn_methods,
      (nj_u2)(sizeof(conn_methods) / sizeof(conn_methods[0])) },
    { NJ_C_SISMSLISTEN, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, connlistener_methods,
      (nj_u2)(sizeof(connlistener_methods) / sizeof(connlistener_methods[0])) },
    { NJ_C_SISMS, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, sms_methods,
      (nj_u2)(sizeof(sms_methods) / sizeof(sms_methods[0])) },
    { NJ_C_SICGC, NJ_C_GAMECANVAS, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT,
      NULL, 0u, cgc_methods,
      (nj_u2)(sizeof(cgc_methods) / sizeof(cgc_methods[0])) },
    { NJ_C_SITLAYER, NJ_C_LAYER, NJ_ACC_PUBLIC,
      tlayer_fields,
      (nj_u2)(sizeof(tlayer_fields) / sizeof(tlayer_fields[0])),
      tlayer_methods,
      (nj_u2)(sizeof(tlayer_methods) / sizeof(tlayer_methods[0])) },
    { NJ_C_SIMGR, "javax/microedition/media/Manager", NJ_ACC_PUBLIC,
      NULL, 0u, smgr_methods,
      (nj_u2)(sizeof(smgr_methods) / sizeof(smgr_methods[0])) },
    { NJ_C_SIPLAYER, "javax/microedition/media/Controllable",
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, splayer_methods,
      (nj_u2)(sizeof(splayer_methods) / sizeof(splayer_methods[0])) },
    { NJ_C_SICONTROLABLE, "java/lang/Object",
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, scontrollable_methods,
      (nj_u2)(sizeof(scontrollable_methods) / sizeof(scontrollable_methods[0])) },
    { NJ_C_SICONTROL, NJ_C_JPCTRL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, NULL, 0u },
    { NJ_C_SIPLISTEN, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      splisten_fields,
      (nj_u2)(sizeof(splisten_fields) / sizeof(splisten_fields[0])),
      splisten_methods,
      (nj_u2)(sizeof(splisten_methods) / sizeof(splisten_methods[0])) },
    { NJ_C_SIMEXC, "javax/microedition/media/MediaException", NJ_ACC_PUBLIC,
      NULL, 0u, smexc_methods,
      (nj_u2)(sizeof(smexc_methods) / sizeof(smexc_methods[0])) },
    { NJ_C_SINOTALLOW, "java/lang/Exception", NJ_ACC_PUBLIC,
      NULL, 0u, snotallow_methods,
      (nj_u2)(sizeof(snotallow_methods) / sizeof(snotallow_methods[0])) },
    { NJ_C_SIVOL, NJ_C_SICONTROL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, svol_methods,
      (nj_u2)(sizeof(svol_methods) / sizeof(svol_methods[0])) },
    { NJ_C_SIDEBUG, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, sdebug_methods,
      (nj_u2)(sizeof(sdebug_methods) / sizeof(sdebug_methods[0])) },
    { NJ_C_SISTRCONV, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, sstrconv_methods,
      (nj_u2)(sizeof(sstrconv_methods) / sizeof(sstrconv_methods[0])) },
    { NJ_C_SIPUSH, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, spush_methods,
      (nj_u2)(sizeof(spush_methods) / sizeof(spush_methods[0])) },
    { NJ_C_SIVODSND, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, svodsnd_methods,
      (nj_u2)(sizeof(svodsnd_methods) / sizeof(svodsnd_methods[0])) },
    { NJ_C_SIVODSPL, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, svodspl_methods,
      (nj_u2)(sizeof(svodspl_methods) / sizeof(svodspl_methods[0])) },
    { NJ_C_SIVODTRK, "java/lang/Object", NJ_ACC_PUBLIC,
      svodtrk_fields,
      (nj_u2)(sizeof(svodtrk_fields) / sizeof(svodtrk_fields[0])),
      svodtrk_methods,
      (nj_u2)(sizeof(svodtrk_methods) / sizeof(svodtrk_methods[0])) },
    { NJ_C_SIVODDC, "java/lang/Object", NJ_ACC_PUBLIC,
      svoddc_fields,
      (nj_u2)(sizeof(svoddc_fields) / sizeof(svoddc_fields[0])),
      svoddc_methods,
      (nj_u2)(sizeof(svoddc_methods) / sizeof(svoddc_methods[0])) },
    { NJ_C_SIVODML, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      svodml_fields,
      (nj_u2)(sizeof(svodml_fields) / sizeof(svodml_fields[0])),
      svodml_methods,
      (nj_u2)(sizeof(svodml_methods) / sizeof(svodml_methods[0])) },
    { NJ_C_SIVODRSL, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, svodrsl_methods,
      (nj_u2)(sizeof(svodrsl_methods) / sizeof(svodrsl_methods[0])) },
    { NJ_C_SIVODSAL, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, svodsal_methods,
      (nj_u2)(sizeof(svodsal_methods) / sizeof(svodsal_methods[0])) },
    { NJ_C_SIVODTL, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, svodtl_methods,
      (nj_u2)(sizeof(svodtl_methods) / sizeof(svodtl_methods[0])) },
    { NJ_C_SIMOTVIB, "java/lang/Object", NJ_ACC_PUBLIC,
      NULL, 0u, smotvib_methods,
      (nj_u2)(sizeof(smotvib_methods) / sizeof(smotvib_methods[0])) },
    { NJ_C_SISAMAUD, "java/lang/Object", NJ_ACC_PUBLIC,
      ssamaud_fields,
      (nj_u2)(sizeof(ssamaud_fields) / sizeof(ssamaud_fields[0])),
      ssamaud_methods,
      (nj_u2)(sizeof(ssamaud_methods) / sizeof(ssamaud_methods[0])) }
};
const int nj_lib_siemens_class_count =
    (int)(sizeof(nj_lib_siemens_classes) / sizeof(nj_lib_siemens_classes[0]));

const nj_native_entry nj_lib_siemens_table[] = {
    { NJ_C_SIMEXC, "<init>", "()V", siemens_media_exc_init },
    { NJ_C_SIMEXC, "<init>", "(Ljava/lang/String;)V",
      siemens_media_exc_init_str },
    { NJ_C_SIMEXC, "<init>", "(Ljava/lang/Exception;)V",
      siemens_media_exc_init_exc },
    { NJ_C_SINOTALLOW, "<init>", "()V", siemens_media_exc_init },
    { NJ_C_SINOTALLOW, "<init>", "(Ljava/lang/String;)V",
      siemens_media_exc_init_str },
    { NJ_C_SILAYER, "<init>", "(II)V", siemens_layer_init },
    { NJ_C_SILAYER, "<init>", "(L" NJ_C_IMAGE ";)V", siemens_layer_init_image },
    { NJ_C_SILAYER, "setPosition", "(II)V", siemens_layer_set_position },
    { NJ_C_SILAYER, "move", "(II)V", siemens_layer_move },
    { NJ_C_SILAYER, "getX", "()I", siemens_layer_get_x },
    { NJ_C_SILAYER, "getY", "()I", siemens_layer_get_y },
    { NJ_C_SILAYER, "getWidth", "()I", siemens_layer_get_width },
    { NJ_C_SILAYER, "getHeight", "()I", siemens_layer_get_height },
    { NJ_C_SILAYER, "setVisible", "(Z)V", siemens_layer_set_visible },
    { NJ_C_SILAYER, "isVisible", "()Z", siemens_layer_is_visible },
    { NJ_C_SILAYER, "setWidth", "(I)V", siemens_layer_set_width },
    { NJ_C_SILAYER, "setHeight", "(I)V", siemens_layer_set_height },
    { NJ_C_SILAYER, "paint", "(L" NJ_C_GRAPHICS ";)V", siemens_layer_paint },
    { NJ_C_SILMGR, "<init>", "()V", siemens_lm_init },
    { NJ_C_SILMGR, "append", "(L" NJ_C_SILAYER ";)V", siemens_lm_append },
    { NJ_C_SILMGR, "insert", "(L" NJ_C_SILAYER ";I)V", siemens_lm_insert },
    { NJ_C_SILMGR, "getLayerAt", "(I)L" NJ_C_SILAYER ";", siemens_lm_get_layer },
    { NJ_C_SILMGR, "getSize", "()I", siemens_lm_get_size },
    { NJ_C_SILMGR, "remove", "(L" NJ_C_SILAYER ";)V", siemens_lm_remove },
    { NJ_C_SILMGR, "paint", "(L" NJ_C_GRAPHICS ";II)V", siemens_lm_paint },
    { NJ_C_SILMGR, "setViewWindow", "(IIII)V", siemens_lm_set_view },
    { NJ_C_SISPRITE, "<init>", "(L" NJ_C_IMAGE ";)V", siemens_sprite_init1 },
    { NJ_C_SISPRITE, "<init>", "(L" NJ_C_IMAGE ";II)V", siemens_sprite_init3 },
    { NJ_C_SISPRITE, "<init>", "(L" NJ_C_SISPRITE ";)V", siemens_sprite_init_copy },
    { NJ_C_SISPRITE, "setCollisionRectangle", "(IIII)V", siemens_sprite_set_collision },
    { NJ_C_SISPRITE, "collidesWith", "(L" NJ_C_SISPRITE ";Z)Z", siemens_sprite_collides },
    { NJ_C_SISPRITE, "setImage", "(L" NJ_C_IMAGE ";II)V", siemens_sprite_set_image },
    { NJ_C_SISPRITE, "setFrame", "(I)V", siemens_sprite_set_frame },
    { NJ_C_SISPRITE, "getFrame", "()I", siemens_sprite_get_frame },
    { NJ_C_SISPRITE, "getRawFrameCount", "()I", siemens_sprite_frame_count },
    { NJ_C_SISPRITE, "getFrameSequenceLength", "()I", siemens_sprite_seq_length },
    { NJ_C_SISPRITE, "nextFrame", "()V", siemens_sprite_next },
    { NJ_C_SISPRITE, "prevFrame", "()V", siemens_sprite_prev },
    { NJ_C_SISPRITE, "paint", "(L" NJ_C_GRAPHICS ";)V", siemens_sprite_paint },
    { NJ_C_SIXIMG, "<init>", "(L" NJ_C_IMAGE ";)V", siemens_ximg_init },
    { NJ_C_SIXIMG, "blitToScreen", "(II)V", siemens_ximg_blit },
    { NJ_C_SIXIMG, "clear", "(B)V", siemens_ximg_clear },
    { NJ_C_SIXIMG, "getImage", "()L" NJ_C_IMAGE ";", siemens_ximg_get_image },
    { NJ_C_SIXIMG, "getPixel", "(II)I", siemens_ximg_get_pixel },
    { NJ_C_SIXIMG, "setPixel", "(IIB)V", siemens_ximg_set_pixel },
    { NJ_C_SIXIMG, "getPixelBytes", "([BIIII)V", siemens_ximg_get_pixels },
    { NJ_C_SIXIMG, "setPixels", "([BIIII)V", siemens_ximg_set_pixels },
    { NJ_C_SILIGHT, "setLightOn", "()V", siemens_light_on },
    { NJ_C_SILIGHT, "setLightOff", "()V", siemens_light_off },
    { NJ_C_SIVIB, "<init>", "()V", siemens_vibrator_init },
    { NJ_C_SIVIB, "triggerVibrator", "(I)V", siemens_vibrator_trigger },
    { NJ_C_SIVIB, "startVibrator", "()V", siemens_vibrator_start },
    { NJ_C_SIVIB, "stopVibrator", "()V", siemens_vibrator_stop },
    { NJ_C_SISOUND, "<init>", "()V", siemens_sound_init },
    { NJ_C_SISOUND, "playTone", "(II)V", siemens_sound_play_tone },
    { NJ_C_SIMELODY, "<init>", "()V", siemens_melody_init },
    { NJ_C_SIMELODY, "<init>", "([B)V", siemens_melody_init_data },
    { NJ_C_SIMELODY, "play", "()V", siemens_melody_play },
    { NJ_C_SIMELODY, "stop", "()V", siemens_melody_stop },
    { NJ_C_SIMCOMP, "<init>", "()V", siemens_melodycomposer_init },
    { NJ_C_SIMCOMP, "getMelody",
      "()Lcom/siemens/mp/game/Melody;", siemens_melodycomposer_get },
    { NJ_C_SIMCOMP, "appendNote", "(II)V", siemens_melodycomposer_append },
    { NJ_C_SIMCOMP, "setBPM", "(I)V", siemens_melodycomposer_bpm },
    { NJ_C_SIMCOMP, "resetMelody", "()V", siemens_melodycomposer_reset },
    { NJ_C_SIMCOMP, "length", "()I", siemens_melodycomposer_length },
    { NJ_C_SIMCOMP, "maxLength", "()I", siemens_melodycomposer_max },
    { NJ_C_SIGOBJ, "<init>", "()V", siemens_gobj_init },
    { NJ_C_SIGOBJ, "setVisible", "(Z)V", siemens_gobj_set_visible },
    { NJ_C_SIGOBJ, "getVisible", "()Z", siemens_gobj_get_visible },
    { NJ_C_SIGOBJ, "paint", "(L" NJ_C_GRAPHICS ";II)V", siemens_gobj_paint },
    { NJ_C_SIGOMGR, "<init>", "()V", siemens_gom_init },
    { NJ_C_SIGOMGR, "addObject",
      "(Lcom/siemens/mp/game/GraphicObject;)V", siemens_gom_add },
    { NJ_C_SIGOMGR, "insertObject",
      "(Lcom/siemens/mp/game/GraphicObject;I)V", siemens_gom_insert },
    { NJ_C_SIGOMGR, "deleteObject",
      "(Lcom/siemens/mp/game/GraphicObject;)V", siemens_gom_delete_obj },
    { NJ_C_SIGOMGR, "deleteObject", "(I)V", siemens_gom_delete_at },
    { NJ_C_SIGOMGR, "getObjectAt",
      "(I)Lcom/siemens/mp/game/GraphicObject;", siemens_gom_get_at },
    { NJ_C_SIGOMGR, "getObjectPosition",
      "(Lcom/siemens/mp/game/GraphicObject;)I", siemens_gom_position },
    { NJ_C_SIGOMGR, "createTextureBits", "(II[B)[B",
      siemens_gom_texture_bits },
    { NJ_C_SIGOMGR, "paint", "(L" NJ_C_SIXIMG ";II)V",
      siemens_gom_paint_ext },
    { NJ_C_SIGOMGR, "paint", "(L" NJ_C_IMAGE ";II)V", siemens_gom_paint },
    { NJ_C_SISPRITE2, "<init>", "([BIII[BII)V",
      siemens_gamsprite_init_bytes },
    { NJ_C_SISPRITE2, "<init>", "(L" NJ_C_IMAGE ";L" NJ_C_IMAGE ";I)V",
      siemens_gamsprite_init_images },
    { NJ_C_SISPRITE2, "<init>",
      "(Lcom/siemens/mp/game/ExtendedImage;Lcom/siemens/mp/game/ExtendedImage;I)V",
      siemens_gamsprite_init_ext },
    { NJ_C_SISPRITE2, "setPosition", "(II)V",
      siemens_gamsprite_set_position },
    { NJ_C_SISPRITE2, "getXPosition", "()I", siemens_gamsprite_get_x },
    { NJ_C_SISPRITE2, "getYPosition", "()I", siemens_gamsprite_get_y },
    { NJ_C_SISPRITE2, "setCollisionRectangle", "(IIII)V",
      siemens_gamsprite_set_coll },
    { NJ_C_SISPRITE2, "setFrame", "(I)V", siemens_gamsprite_set_frame },
    { NJ_C_SISPRITE2, "getFrame", "()I", siemens_gamsprite_get_frame },
    { NJ_C_SISPRITE2, "isCollidingWith",
      "(Lcom/siemens/mp/game/Sprite;)Z", siemens_gamsprite_collides },
    { NJ_C_SISPRITE2, "isCollidingWithPos", "(II)Z",
      siemens_gamsprite_collides_pos },
    { NJ_C_SISPRITE2, "paint", "(L" NJ_C_GRAPHICS ";II)V",
      siemens_gamsprite_paint },
    { NJ_C_SITBG, "<init>", "([B[B[BII)V", siemens_tbg_init_bytes },
    { NJ_C_SITBG, "<init>", "(L" NJ_C_IMAGE ";L" NJ_C_IMAGE ";[BII)V",
      siemens_tbg_init_images },
    { NJ_C_SITBG, "<init>",
      "(Lcom/siemens/mp/game/ExtendedImage;Lcom/siemens/mp/game/ExtendedImage;[BII)V",
      siemens_tbg_init_ext },
    { NJ_C_SITBG, "setPositionInMap", "(II)V", siemens_tbg_set_pos },
    { NJ_C_SITBG, "paint", "(L" NJ_C_GRAPHICS ";II)V", siemens_tbg_paint },
    { NJ_C_SIUI, "createRGBImage", "([BIII)L" NJ_C_IMAGE ";",
      siemens_ui_create_rgb },
    { NJ_C_SIUI, "createImageFromBitmap", "([BII)L" NJ_C_IMAGE ";",
      siemens_ui_create_bitmap },
    { NJ_C_SIUI, "createTransparentImageFromBitmap",
      "([BII)L" NJ_C_IMAGE ";", siemens_ui_create_transparent_bitmap },
    { NJ_C_SIUI, "createImageWithoutScaling", "(Ljava/lang/String;)L" NJ_C_IMAGE ";",
      siemens_ui_create_no_scale },
    { NJ_C_SIUI, "mirrorImageHorizontally", "(L" NJ_C_IMAGE ";)V",
      siemens_ui_mirror_h },
    { NJ_C_SIUI, "mirrorImageVertically", "(L" NJ_C_IMAGE ";)V",
      siemens_ui_mirror_v },
    { NJ_C_SIUI, "getNativeImage",
      "(Lcom/siemens/mp/ui/Image;)Ljavax/microedition/lcdui/Image;",
      siemens_ui_get_native },
    { NJ_C_SIFILE, "<init>", "()V", siemens_file_init },
    { NJ_C_SIFILE, "open", "(Ljava/lang/String;)I", siemens_file_open },
    { NJ_C_SIFILE, "close", "(I)I", siemens_file_close },
    { NJ_C_SIFILE, "read", "(I[BII)I", siemens_file_read },
    { NJ_C_SIFILE, "write", "(I[BII)I", siemens_file_write },
    { NJ_C_SIFILE, "length", "(I)I", siemens_file_length },
    { NJ_C_SIFILE, "seek", "(II)I", siemens_file_seek },
    { NJ_C_SIFILE, "exists", "(Ljava/lang/String;)I", siemens_file_exists },
    { NJ_C_SIFILE, "delete", "(Ljava/lang/String;)I", siemens_file_delete },
    { NJ_C_SIFILE, "isDirectory", "(Ljava/lang/String;)Z",
      siemens_file_is_dir },
    { NJ_C_SIFILE, "rename", "(Ljava/lang/String;Ljava/lang/String;)I",
      siemens_file_rename },
    { NJ_C_SIFILE, "spaceAvailable", "()I", siemens_file_space },
    { NJ_C_SIFILE, "list", "(Ljava/lang/String;)[Ljava/lang/String;",
      siemens_file_list },
    { NJ_C_SIFILE, "buildPath", "(Ljava/lang/String;)Ljava/lang/String;",
      siemens_file_build_path },
    { NJ_C_SIFILE, "checkFileName", "(Ljava/lang/String;)I",
      siemens_file_check_name },
    { NJ_C_SIFILE, "copy", "(Ljava/lang/String;Ljava/lang/String;)I",
      siemens_file_copy },
    { NJ_C_SIFILE, "debugWrite", "(Ljava/lang/String;Ljava/lang/String;)I",
      siemens_file_debug_write },
    { NJ_C_SIFILE, "truncate", "(II)V", siemens_file_truncate },
    { NJ_C_SISMSCONN, "<init>", "(Ljava/lang/String;)V", siemens_conn_init },
    { NJ_C_SISMSCONN, "send", "([B)V", siemens_conn_send },
    { NJ_C_SISMSCONN, "setListener", "(L" NJ_C_SISMSLISTEN ";)V",
      siemens_conn_set_listener },
    { NJ_C_SISMSCONN, "getListener", "()L" NJ_C_SISMSLISTEN ";",
      siemens_conn_get_listener },
    { NJ_C_SISMS, "<init>", "()V", siemens_sms_init },
    { NJ_C_SISMS, "send", "(Ljava/lang/String;Ljava/lang/String;)I",
      siemens_sms_send_str },
    { NJ_C_SISMS, "send", "(Ljava/lang/String;[B)I", siemens_sms_send_bytes },
    { NJ_C_SICGC, "<init>", "(Z)V", siemens_cgc_init },
    { NJ_C_SICGC, "flushGraphics", "()V", siemens_cgc_flush },
    { NJ_C_SICGC, "keyPressed", "(I)V", siemens_cgc_key_pressed },
    { NJ_C_SITLAYER, "<init>", "(IIL" NJ_C_IMAGE ";II)V", siemens_tlayer_init },
    { NJ_C_SITLAYER, "setCell", "(III)V", siemens_tlayer_set_cell },
    { NJ_C_SITLAYER, "getCell", "(II)I", siemens_tlayer_get_cell },
    { NJ_C_SITLAYER, "fillCells", "(IIIII)V", siemens_tlayer_fill_cells },
    { NJ_C_SITLAYER, "getColumns", "()I", siemens_tlayer_columns },
    { NJ_C_SITLAYER, "getRows", "()I", siemens_tlayer_rows },
    { NJ_C_SITLAYER, "getCellWidth", "()I",
      siemens_tlayer_get_cell_width },
    { NJ_C_SITLAYER, "getCellHeight", "()I",
      siemens_tlayer_get_cell_height },
    { NJ_C_SITLAYER, "createAnimatedTile", "(I)I",
      siemens_tlayer_create_animated },
    { NJ_C_SITLAYER, "setAnimatedTile", "(II)V",
      siemens_tlayer_set_animated },
    { NJ_C_SITLAYER, "getAnimatedTile", "(I)I",
      siemens_tlayer_get_animated },
    { NJ_C_SITLAYER, "setStaticTileSet", "(L" NJ_C_IMAGE ";II)V",
      siemens_tlayer_set_tileset },
    { NJ_C_SITLAYER, "paint", "(L" NJ_C_GRAPHICS ";)V", siemens_tlayer_paint },
    { NJ_C_SIMGR, "createPlayer",
      "(Ljava/lang/String;)Lcom/siemens/mp/media/Player;",
      siemens_mgr_create_str },
    { NJ_C_SIMGR, "createPlayer",
      "(Ljava/io/InputStream;Ljava/lang/String;)Lcom/siemens/mp/media/Player;",
      siemens_mgr_create_stream },
    { NJ_C_SIMGR, "getSupportedContentTypes",
      "(Ljava/lang/String;)[Ljava/lang/String;", siemens_mgr_content_types },
    { NJ_C_SIMGR, "getSupportedProtocols",
      "(Ljava/lang/String;)[Ljava/lang/String;", siemens_mgr_protocols },
    { NJ_C_SIMGR, "playTone", "(III)V", siemens_mgr_play_tone },
    { NJ_C_SIPLAYER, "addPlayerListener", "(L" NJ_C_SIPLISTEN ";)V",
      siemens_player_add_listener_si },
    { NJ_C_SIPLAYER, "removePlayerListener", "(L" NJ_C_SIPLISTEN ";)V",
      siemens_player_remove_listener_si },
    { NJ_C_SIPLAYER, "getControl", "(Ljava/lang/String;)L" NJ_C_SICONTROL ";",
      siemens_controllable_get_control },
    { NJ_C_SIPLAYER, "getControls", "()[L" NJ_C_SICONTROL ";",
      siemens_controllable_get_controls },
    { NJ_C_SINMEM, "<init>", "()V", siemens_nativemem_init },
    { NJ_C_SIDEBUG, "<init>", "()V", siemens_nativemem_init },
    { NJ_C_SIDEBUG, "breakpoint", "()V", siemens_debug_breakpoint },
    { NJ_C_SISTRCONV, "Unicode2GSM", "(Ljava/lang/String;)[B",
      siemens_stringconverter_gsm },
    { NJ_C_SIPUSH, "listConnections", "(Z)[Ljava/lang/String;",
      siemens_push_list },
    { NJ_C_SIVODSND, "<init>", "(Ljava/lang/String;)V",
      siemens_vod_sound_init },
    { NJ_C_SIVODSND, "<init>", "([B)V", siemens_vod_sound_init },
    { NJ_C_SIVODSPL, "getPlayer",
      "()Lcom/vodafone/v10/sound/SoundPlayer;",
      siemens_vod_player_get_player },
    { NJ_C_SIVODSPL, "getTrack",
      "()Lcom/vodafone/v10/sound/SoundTrack;", siemens_vod_player_get_track },
    { NJ_C_SIVODSPL, "getTrack",
      "(I)Lcom/vodafone/v10/sound/SoundTrack;", siemens_vod_player_get_track },
    { NJ_C_SIVODSPL, "disposeTrack",
      "(Lcom/vodafone/v10/sound/SoundTrack;)V", siemens_vod_player_dispose_track },
    { NJ_C_SIVODTRK, "<init>", "()V", siemens_vod_track_init },
    { NJ_C_SIVODTRK, "<init>", "(I)V", siemens_vod_track_init },
    { NJ_C_SIVODTRK, "getSound", "()Lcom/vodafone/v10/sound/Sound;",
      siemens_vod_track_get_sound },
    { NJ_C_SIVODTRK, "getState", "()I", siemens_vod_track_get_state },
    { NJ_C_SIVODTRK, "play", "()V", siemens_vod_track_play_default },
    { NJ_C_SIVODTRK, "play", "(I)V", siemens_vod_track_play },
    { NJ_C_SIVODTRK, "stop", "()V", siemens_vod_track_stop },
    { NJ_C_SIVODTRK, "setSound",
      "(Lcom/vodafone/v10/sound/Sound;)V", siemens_vod_track_set_sound },
    { NJ_C_SIVODTRK, "removeSound", "()V", siemens_vod_track_remove_sound },
    { NJ_C_SIVODTRK, "setVolume", "(I)V", siemens_vod_track_set_volume },
    { NJ_C_SIVODDC, "<init>", "()V", siemens_vod_dc_init },
    { NJ_C_SIVODDC, "getDefaultDeviceControl", "()L" NJ_C_SIVODDC ";",
      siemens_vod_dc_get_default },
    { NJ_C_SIVODDC, "setMailListener", "(L" NJ_C_SIVODML ";)V",
      siemens_vod_dc_noop },
    { NJ_C_SIVODDC, "setRingStateListener", "(L" NJ_C_SIVODRSL ";)V",
      siemens_vod_dc_noop },
    { NJ_C_SIVODDC, "setScheduledAlarmListener", "(L" NJ_C_SIVODSAL ";)V",
      siemens_vod_dc_noop },
    { NJ_C_SIVODDC, "setTelephonyListener", "(L" NJ_C_SIVODTL ";)V",
      siemens_vod_dc_noop },
    { NJ_C_SIVODDC, "blink", "(III)V", siemens_vod_dc_noop },
    { NJ_C_SIVODDC, "getDeviceState", "(I)I",
      siemens_vod_dc_get_device_state },
    { NJ_C_SIVODDC, "getKeyRepeatState", "(I)Z", siemens_vod_dc_false },
    { NJ_C_SIVODDC, "isDeviceActive", "(I)Z", siemens_vod_dc_false },
    { NJ_C_SIVODDC, "setDeviceActive", "(IZ)Z", siemens_vod_dc_set_active },
    { NJ_C_SIVODDC, "setKeyRepeatState", "(IZ)Z", siemens_vod_dc_false },
    { NJ_C_SIMOTVIB, "vibrateFor", "(I)V", siemens_mot_vibrate },
    { NJ_C_SIMOTVIB, "vibratorOff", "()V", siemens_mot_vibrator_off },
    { NJ_C_SISAMAUD, "<init>", "(ILjava/lang/String;)V",
      siemens_samsung_aud_init },
    { NJ_C_SISAMAUD, "<init>", "(I[BII)V", siemens_samsung_aud_init },
    { NJ_C_SISAMAUD, "play", "(II)V", siemens_samsung_aud_play },
    { NJ_C_SISAMAUD, "isSupported", "()Z",
      siemens_samsung_aud_supported },
    { NJ_C_SISAMAUD, "pause", "()V", siemens_samsung_aud_noop },
    { NJ_C_SISAMAUD, "resume", "()V", siemens_samsung_aud_noop },
    { NJ_C_SISAMAUD, "stop", "()V", siemens_samsung_aud_noop },
    { NJ_C_SISAMAUD, "isRunning", "()Z", siemens_samsung_aud_running },
    { NJ_C_SISAMAUD, "close", "()V", siemens_samsung_aud_noop }
};
const int nj_lib_siemens_count =
    (int)(sizeof(nj_lib_siemens_table) / sizeof(nj_lib_siemens_table[0]));

static void si_const_int_desc(nj_vm *vm, const char *cls, const char *name,
                              const char *desc, nj_s4 value)
{
    nj_field *f = nj_field_lookup(vm, cls, name, desc, 1);
    if (f != NULL) {
        nj_field_write_int(vm, NULL, f, value);
    }
}

static void si_const_str(nj_vm *vm, const char *cls, const char *name,
                         const char *value)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "Ljava/lang/String;", 1);
    if (f != NULL && value != NULL) {
        nj_field_write_ref(vm, NULL, f, nj_string_new(vm, value));
    }
}

static void si_const_str_array(nj_vm *vm, const char *cls, const char *name,
                               const char *const *values, int n)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "[Ljava/lang/String;", 1);
    nj_ref arr;
    nj_u4 mark;
    int i;

    if (f == NULL) {
        return;
    }
    arr = nj_array_new(vm, "java/lang/String", (nj_u4)n);
    if (!arr) {
        return;
    }
    nj_field_write_ref(vm, NULL, f, arr);
    mark = nj_root_mark(vm);
    arr = nj_root(vm, arr);
    for (i = 0; i < n; i++) {
        nj_u4 smark = nj_root_mark(vm);
        nj_ref s = nj_root(vm, nj_string_new(vm, values[i]));
        nj_array_set_ref(arr, (nj_u4)i, s);
        nj_root_release(vm, smark);
    }
    nj_root_release(vm, mark);
}

nj_status nj_siemens_late_init(nj_vm *vm)
{
    static const char *listener_names[] = {
        "BUFFERING_STARTED", "BUFFERING_STOPPED", "CLOSED",
        "DEVICE_AVAILABLE", "DEVICE_UNAVAILABLE", "DURATION_UPDATED",
        "END_OF_MEDIA", "ERROR", "RECORD_ERROR", "RECORD_STARTED",
        "RECORD_STOPPED", "SIZE_CHANGED", "STARTED", "STOPPED",
        "STOPPED_AT_TIME", "VOLUME_CHANGED"
    };
    size_t i;
    if (!vm) {
        return NJ_ERR;
    }
    for (i = 0; i < sizeof(si_mcomp_constants) /
                    sizeof(si_mcomp_constants[0]); i++) {
        si_const_int_desc(vm, NJ_C_SIMCOMP, si_mcomp_constants[i].name,
                          si_mcomp_constants[i].desc,
                          si_mcomp_constants[i].value);
    }
    si_const_int_desc(vm, NJ_C_SIFILE, "INSIDE_STORAGE_PATH", "I", 1);
    si_const_int_desc(vm, NJ_C_SIFILE, "OUTSIDE_STORAGE_PATH", "I", 0);
    si_const_str(vm, NJ_C_SIFILE, "STORAGE_DRIVE", "a:");
    si_const_int_desc(vm, NJ_C_SISAMAUD, "TYPE_MMF", "I", 1);
    si_const_int_desc(vm, NJ_C_SISAMAUD, "TYPE_MP3", "I", 2);
    si_const_int_desc(vm, NJ_C_SISAMAUD, "TYPE_MIDI", "I", 3);
    si_const_int_desc(vm, NJ_C_SIVODDC, "BATTERY", "I", 1);
    si_const_int_desc(vm, NJ_C_SIVODDC, "FIELD_INTENSITY", "I", 2);
    si_const_int_desc(vm, NJ_C_SIVODDC, "KEY_STATE", "I", 3);
    si_const_int_desc(vm, NJ_C_SIVODDC, "VIBRATION", "I", 4);
    si_const_int_desc(vm, NJ_C_SIVODDC, "BACK_LIGHT", "I", 5);
    si_const_int_desc(vm, NJ_C_SIVODDC, "EIGHT_DIRECTIONS", "I", 6);
    si_const_int_desc(vm, NJ_C_SIVODML, "SMS", "I", 1);
    si_const_int_desc(vm, NJ_C_SIVODML, "MMS", "I", 2);
    si_const_int_desc(vm, NJ_C_SIVODML, "CBS", "I", 3);
    si_const_int_desc(vm, NJ_C_SIVODML, "WEB", "I", 4);
    {
        static const char *const mime_types[] = {
            "audio/mmf", "audio/mp3", "audio/midi"
        };
        si_const_str_array(vm, NJ_C_SISAMAUD, "formatMIMEType", mime_types,
                           3);
    }
    for (i = 0; i < sizeof(listener_names) / sizeof(listener_names[0]); i++) {
        si_const_str(vm, NJ_C_SIPLISTEN, listener_names[i],
                     listener_names[i]);
    }
    return NJ_OK;
}
