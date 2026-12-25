/*
 * Vodafone V10 J3D (com.vodafone.v10.graphics.j3d).
 *
 * This is a compatibility layer over the Micro3D implementation in this
 * translation unit.  The nine J3D classes subclass their Micro3D counterparts
 * so they inherit the fixed-point vector/matrix/scene storage and helpers;
 * only the public J3D names and return types live in the tables below.
 *
 * Included by nj_lib_mascot.c after nj_mascot_scene.inc and
 * nj_mascot_commands.inc, before the builtin class/native tables.
 */

#define J3D_C_V3  "com/vodafone/v10/graphics/j3d/Vector3D"
#define J3D_C_XF  "com/vodafone/v10/graphics/j3d/AffineTrans"
#define J3D_C_U3D "com/vodafone/v10/graphics/j3d/Util3D"
#define J3D_C_FIG "com/vodafone/v10/graphics/j3d/Figure"
#define J3D_C_FL  "com/vodafone/v10/graphics/j3d/FigureLayout"
#define J3D_C_TEX "com/vodafone/v10/graphics/j3d/Texture"
#define J3D_C_LIG "com/vodafone/v10/graphics/j3d/Light"
#define J3D_C_FX  "com/vodafone/v10/graphics/j3d/Effect3D"
#define J3D_C_AT  "com/vodafone/v10/graphics/j3d/ActionTable"
#define J3D_C_G3D "com/vodafone/v10/graphics/j3d/Graphics3D"

#define J3D_T_V3  "L" J3D_C_V3 ";"
#define J3D_T_XF  "L" J3D_C_XF ";"
#define J3D_T_FIG "L" J3D_C_FIG ";"
#define J3D_T_FL  "L" J3D_C_FL ";"
#define J3D_T_TEX "L" J3D_C_TEX ";"
#define J3D_T_LIG "L" J3D_C_LIG ";"
#define J3D_T_FX  "L" J3D_C_FX ";"
#define J3D_T_AT  "L" J3D_C_AT ";"

#define J3D_D_CMD_LIST  "(" J3D_T_TEX "II" J3D_T_FL J3D_T_FX "[I)V"
#define J3D_D_CMD_LIST_ARR "([" J3D_T_TEX "II" J3D_T_FL J3D_T_FX "[I)V"
#define J3D_D_FIGURE    "(" J3D_T_FIG "II" J3D_T_FL J3D_T_FX ")V"
#define J3D_D_PRIMITIVES "(" J3D_T_TEX "II" J3D_T_FL J3D_T_FX "II[I[I[I[I)V"

static const nj_builtin_field j3d_fx_fields[] = {
    { "NORMAL_SHADING", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "TOON_SHADING", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};

static const nj_builtin_field j3d_g3d_fields[] = {
    { "COMMAND_AFFINE_INDEX", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_AMBIENT_LIGHT", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_ATTRIBUTE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_CENTER", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_CLIP", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_DIRECTION_LIGHT", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_END", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_FLUSH", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_LIST_VERSION_1_0", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_NOP", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_PARALLEL_SCALE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_PARALLEL_SIZE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_PERSPECTIVE_FOV", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_PERSPECTIVE_WH", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_TEXTURE_INDEX", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "COMMAND_THRESHOLD", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "ENV_ATTR_LIGHTING", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "ENV_ATTR_SEMI_TRANSPARENT", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "ENV_ATTR_SPHERE_MAP", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "ENV_ATTR_TOON_SHADING", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_BLEND_ADD", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_BLEND_HALF", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_BLEND_NORMAL", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_BLEND_SUB", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_COLORKEY", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_LIGHTING", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PATTR_SPHERE_MAP", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_COLOR_NONE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_COLOR_PER_COMMAND", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_COLOR_PER_FACE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_NORMAL_NONE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_NORMAL_PER_FACE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_NORMAL_PER_VERTEX", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_POINT_SPRITE_PARAMS_PER_CMD", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_POINT_SPRITE_PARAMS_PER_FACE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_POINT_SPRITE_PARAMS_PER_VERTEX", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_TEXURE_COORD", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PDATA_TEXURE_COORD_NONE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "POINT_SPRITE_LOCAL_SIZE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "POINT_SPRITE_NO_PERS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "POINT_SPRITE_PERSPECTIVE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "POINT_SPRITE_PIXEL_SIZE", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PRIMITIVE_LINES", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PRIMITIVE_POINT_SPRITES", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PRIMITIVE_POINTS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PRIMITIVE_QUADS", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL },
    { "PRIMITIVE_TRIANGLES", "I", NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL }
};

static const nj_builtin_method j3d_v3_methods[] = {
    M("<init>", "()V", 0),
    M("<init>", "(III)V", 0),
    M("getX", "()I", NJ_ACC_PUBLIC),
    M("getY", "()I", NJ_ACC_PUBLIC),
    M("getZ", "()I", NJ_ACC_PUBLIC),
    M("setX", "(I)V", NJ_ACC_PUBLIC),
    M("setY", "(I)V", NJ_ACC_PUBLIC),
    M("setZ", "(I)V", NJ_ACC_PUBLIC),
    M("set", "(III)V", NJ_ACC_PUBLIC),
    M("unit", "()V", NJ_ACC_PUBLIC),
    M("innerProduct", "(" J3D_T_V3 ")I", NJ_ACC_PUBLIC),
    M("innerProduct", "(" J3D_T_V3 J3D_T_V3 ")I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("outerProduct", "(" J3D_T_V3 ")V", NJ_ACC_PUBLIC),
    M("outerProduct", "(" J3D_T_V3 J3D_T_V3 ")" J3D_T_V3, NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method j3d_xf_methods[] = {
    M("<init>", "()V", 0),
    M("<init>", "([[I)V", 0),
    M("multiply", "(" J3D_T_XF ")V", NJ_ACC_PUBLIC),
    M("multiply", "(" J3D_T_XF J3D_T_XF ")V", NJ_ACC_PUBLIC),
    M("rotationV", "(" J3D_T_V3 "I)V", NJ_ACC_PUBLIC),
    M("rotationX", "(I)V", NJ_ACC_PUBLIC),
    M("rotationY", "(I)V", NJ_ACC_PUBLIC),
    M("rotationZ", "(I)V", NJ_ACC_PUBLIC),
    M("set", "([I)V", NJ_ACC_PUBLIC),
    M("set", "([[I)V", NJ_ACC_PUBLIC),
    M("setViewTrans", "(" J3D_T_V3 J3D_T_V3 J3D_T_V3 ")V", NJ_ACC_PUBLIC),
    M("transPoint", "(" J3D_T_V3 ")" J3D_T_V3, NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_u3d_methods[] = {
    M("<init>", "()V", 0),
    M("sqrt", "(I)I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("sin", "(I)I", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("cos", "(I)I", NJ_ACC_PUBLIC | NJ_ACC_STATIC)
};

static const nj_builtin_method j3d_fig_methods[] = {
    M("<init>", "([B)V", 0),
    M("<init>", "(Ljava/lang/String;)V", 0),
    M("setPosture", "(" J3D_T_AT "II)V", NJ_ACC_PUBLIC),
    M("setTexture", "(" J3D_T_TEX ")V", NJ_ACC_PUBLIC),
    M("setTexture", "([" J3D_T_TEX ")V", NJ_ACC_PUBLIC),
    M("getNumPattern", "()I", NJ_ACC_PUBLIC),
    M("setPattern", "(I)V", NJ_ACC_PUBLIC),
    M("getNumTextures", "()I", NJ_ACC_PUBLIC),
    M("selectTexture", "(I)V", NJ_ACC_PUBLIC),
    M("getTexture", "()" J3D_T_TEX, NJ_ACC_PUBLIC),
    M("dispose", "()V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_fl_methods[] = {
    M("<init>", "()V", 0),
    M("<init>", "(" J3D_T_XF "IIII)V", 0),
    M("getAffineTrans", "()" J3D_T_XF, NJ_ACC_PUBLIC),
    M("getCenterX", "()I", NJ_ACC_PUBLIC),
    M("getCenterY", "()I", NJ_ACC_PUBLIC),
    M("getScaleX", "()I", NJ_ACC_PUBLIC),
    M("getScaleY", "()I", NJ_ACC_PUBLIC),
    M("setAffineTrans", "(" J3D_T_XF ")V", NJ_ACC_PUBLIC),
    M("setCenter", "(II)V", NJ_ACC_PUBLIC),
    M("setScale", "(II)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_tex_methods[] = {
    M("<init>", "([BZ)V", 0),
    M("<init>", "(Ljava/lang/String;Z)V", 0),
    M("dispose", "()V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_lig_methods[] = {
    M("<init>", "()V", 0),
    M("<init>", "(" J3D_T_V3 "II)V", 0),
    M("getDirection", "()" J3D_T_V3, NJ_ACC_PUBLIC),
    M("getAmbIntensity", "()I", NJ_ACC_PUBLIC),
    M("getDirIntensity", "()I", NJ_ACC_PUBLIC),
    M("setDirection", "(" J3D_T_V3 ")V", NJ_ACC_PUBLIC),
    M("setAmbIntensity", "(I)V", NJ_ACC_PUBLIC),
    M("setDirIntensity", "(I)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_fx_methods[] = {
    M("<init>", "()V", 0),
    M("<init>", "(" J3D_T_LIG "IZ" J3D_T_TEX ")V", 0),
    M("getLight", "()" J3D_T_LIG, NJ_ACC_PUBLIC),
    M("getShading", "()I", NJ_ACC_PUBLIC),
    M("getSphereMap", "()" J3D_T_TEX, NJ_ACC_PUBLIC),
    M("getThreshold", "()I", NJ_ACC_PUBLIC),
    M("getThresholdHigh", "()I", NJ_ACC_PUBLIC),
    M("getThresholdLow", "()I", NJ_ACC_PUBLIC),
    M("isSemiTransparentEnabled", "()Z", NJ_ACC_PUBLIC),
    M("setLight", "(" J3D_T_LIG ")V", NJ_ACC_PUBLIC),
    M("setSemiTransparentEnabled", "(Z)V", NJ_ACC_PUBLIC),
    M("setShading", "(I)V", NJ_ACC_PUBLIC),
    M("setSphereMap", "(" J3D_T_TEX ")V", NJ_ACC_PUBLIC),
    M("setThreshold", "(III)V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_at_methods[] = {
    M("<init>", "([B)V", 0),
    M("<init>", "(Ljava/lang/String;)V", 0),
    M("<init>", "([BII)V", 0),
    M("getNumAction", "()I", NJ_ACC_PUBLIC),
    M("getNumFrame", "(I)I", NJ_ACC_PUBLIC),
    M("dispose", "()V", NJ_ACC_PUBLIC)
};

static const nj_builtin_method j3d_g3d_methods[] = {
    M("drawCommandList", J3D_D_CMD_LIST, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("drawCommandList", J3D_D_CMD_LIST_ARR, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("drawFigure", J3D_D_FIGURE, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("flush", "()V", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("renderFigure", J3D_D_FIGURE, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("renderPrimitives", J3D_D_PRIMITIVES, NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

/* ------------------------------------------------------------------ */
/* Java-int helpers and J3D natives                                    */
/* ------------------------------------------------------------------ */

NJFN(j3d_u3d_sqrt)
{
    nj_s4 in = NJ_ARG_INT(args, 0);
    nj_u4 n, r;

    if (in < 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "Util3D.sqrt");
    }
    n = (nj_u4)in;
    r = (nj_u4)m3_isqrt((nj_s8)n);
    if (r < 65535u && n - r * r > r) {
        ++r;
    }
    ret->i = (nj_s4)r;
    return NJ_OK;
}

NJFN(j3d_u3d_sin)
{
    ret->i = m3_sin(NJ_ARG_INT(args, 0));
    return NJ_OK;
}

NJFN(j3d_u3d_cos)
{
    ret->i = m3_cos(NJ_ARG_INT(args, 0));
    return NJ_OK;
}

NJFN(j3d_v3_outer_static)
{
    nj_ref a = NJ_ARG_REF(args, 0), b = NJ_ARG_REF(args, 1), out;
    nj_u4 ax, ay, az, bx, by, bz;
    nj_s4 x, y, z;

    if (!a || !b) {
        return nj_throw(vm, "java/lang/NullPointerException", "Vector3D");
    }
    ax = (nj_u4)m3_get(vm, a, "x");
    ay = (nj_u4)m3_get(vm, a, "y");
    az = (nj_u4)m3_get(vm, a, "z");
    bx = (nj_u4)m3_get(vm, b, "x");
    by = (nj_u4)m3_get(vm, b, "y");
    bz = (nj_u4)m3_get(vm, b, "z");
    x = m3_i32(ay * bz - az * by);
    y = m3_i32(az * bx - ax * bz);
    z = m3_i32(ax * by - ay * bx);
    out = nj_object_new(vm, J3D_C_V3);
    if (!out) {
        return NJ_ERR;
    }
    v3_put3(vm, out, x, y, z);
    ret->r = out;
    return NJ_OK;
}

NJFN(j3d_xf_init_zero)
{
    nj_s4 m[M3_NXF];
    int i;

    for (i = 0; i < M3_NXF; i++) {
        m[i] = 0;
    }
    xf_write(vm, NJ_THIS(args), m);
    return NJ_OK;
}

NJFN(j3d_xf_trans_point)
{
    nj_ref self = NJ_THIS(args), v = NJ_ARG_REF(args, 0), out;
    nj_s4 m[M3_NXF], r[3];
    nj_u4 x, y, z, acc;
    int i;

    if (!v) {
        return nj_throw(vm, "java/lang/NullPointerException", "Vector3D");
    }
    xf_read(vm, self, m);
    x = (nj_u4)m3_get(vm, v, "x");
    y = (nj_u4)m3_get(vm, v, "y");
    z = (nj_u4)m3_get(vm, v, "z");
    for (i = 0; i < 3; i++) {
        acc = x * (nj_u4)m[i * 4] + y * (nj_u4)m[i * 4 + 1] +
              z * (nj_u4)m[i * 4 + 2];
        r[i] = m3_i32((nj_u4)m3_asr32((nj_s4)acc, 12) +
                      (nj_u4)m[i * 4 + 3]);
    }
    out = nj_object_new(vm, J3D_C_V3);
    if (!out) {
        return NJ_ERR;
    }
    v3_put3(vm, out, r[0], r[1], r[2]);
    ret->r = out;
    return NJ_OK;
}

static nj_ref j3d_identity_xf(nj_vm *vm)
{
    nj_ref xf = nj_object_new(vm, J3D_C_XF);
    nj_s4 m[M3_NXF];

    if (!xf) {
        return NULL;
    }
    xf_identity(m);
    xf_write(vm, xf, m);
    return xf;
}

static nj_status j3d_store_xf(nj_vm *vm, nj_ref self, nj_ref xf)
{
    if (!xf) {
        xf = j3d_identity_xf(vm);
        if (!xf) {
            return NJ_ERR;
        }
    }
    m3_set_ref(vm, self, "_xf", "L" NJ_C_XF ";", xf);
    return NJ_OK;
}

NJFN(j3d_fl_init)
{
    nj_ref self = NJ_THIS(args);

    m3_set(vm, self, "_p", (nj_s4)M3_PROJ_PARALLEL);
    m3_set(vm, self, "_sx", M3_DEFAULT_SCALE);
    m3_set(vm, self, "_sy", M3_DEFAULT_SCALE);
    m3_set(vm, self, "_cx", 0);
    m3_set(vm, self, "_cy", 0);
    return j3d_store_xf(vm, self, NULL);
}

NJFN(j3d_fl_init5)
{
    nj_ref self = NJ_THIS(args);

    m3_set(vm, self, "_p", (nj_s4)M3_PROJ_PARALLEL);
    if (j3d_store_xf(vm, self, NJ_ARG_REF(args, 0)) != NJ_OK) {
        return NJ_ERR;
    }
    m3_set(vm, self, "_sx", NJ_ARG_INT(args, 1));
    m3_set(vm, self, "_sy", NJ_ARG_INT(args, 2));
    m3_set(vm, self, "_cx", NJ_ARG_INT(args, 3));
    m3_set(vm, self, "_cy", NJ_ARG_INT(args, 4));
    return NJ_OK;
}

NJFN(j3d_fl_get_xf)
{
    nj_ref self = NJ_THIS(args);
    nj_ref xf = m3_ref(vm, self, "_xf", "L" NJ_C_XF ";");

    if (!xf) {
        xf = j3d_identity_xf(vm);
        if (!xf) {
            return NJ_ERR;
        }
        m3_set_ref(vm, self, "_xf", "L" NJ_C_XF ";", xf);
    }
    ret->r = xf;
    return NJ_OK;
}

NJFN(j3d_fl_set_xf)
{
    return j3d_store_xf(vm, NJ_THIS(args), NJ_ARG_REF(args, 0));
}

NJFN(j3d_fl_center)
{
    nj_ref self = NJ_THIS(args);

    m3_set(vm, self, "_cx", NJ_ARG_INT(args, 0));
    m3_set(vm, self, "_cy", NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(j3d_fl_scale)
{
    nj_ref self = NJ_THIS(args);

    m3_set(vm, self, "_sx", NJ_ARG_INT(args, 0));
    m3_set(vm, self, "_sy", NJ_ARG_INT(args, 1));
    return NJ_OK;
}

NJFN(j3d_lig_init)
{
    nj_ref self = NJ_THIS(args);
    nj_ref dir = nj_object_new(vm, J3D_C_V3);

    if (!dir) {
        return NJ_ERR;
    }
    v3_put3(vm, dir, 0, 0, M3_ONE);
    m3_set_ref(vm, self, "_dir", "L" NJ_C_V3 ";", dir);
    m3_set(vm, self, "_dif", M3_ONE);
    m3_set(vm, self, "_amb", 0);
    return NJ_OK;
}

NJFN(j3d_lig_init3)
{
    nj_ref self = NJ_THIS(args), dir = NJ_ARG_REF(args, 0);

    if (!dir) {
        return nj_throw(vm, "java/lang/NullPointerException", "Light direction");
    }
    m3_set_ref(vm, self, "_dir", "L" NJ_C_V3 ";", dir);
    m3_set(vm, self, "_dif", NJ_ARG_INT(args, 1));
    m3_set(vm, self, "_amb", NJ_ARG_INT(args, 2));
    return NJ_OK;
}

NJFN(j3d_lig_set_dir)
{
    nj_ref dir = NJ_ARG_REF(args, 0);

    if (!dir) {
        return nj_throw(vm, "java/lang/NullPointerException", "Light direction");
    }
    m3_set_ref(vm, NJ_THIS(args), "_dir", "L" NJ_C_V3 ";", dir);
    return NJ_OK;
}

NJFN(j3d_lig_get_dir)
{
    nj_ref self = NJ_THIS(args);
    nj_ref dir = m3_ref(vm, self, "_dir", "L" NJ_C_V3 ";");

    if (!dir) {
        dir = nj_object_new(vm, J3D_C_V3);
        if (!dir) {
            return NJ_ERR;
        }
        v3_put3(vm, dir, 0, 0, M3_ONE);
        m3_set_ref(vm, self, "_dir", "L" NJ_C_V3 ";", dir);
    }
    ret->r = dir;
    return NJ_OK;
}

NJFN(j3d_fx_init4)
{
    nj_ref self = NJ_THIS(args);
    nj_ref light = NJ_ARG_REF(args, 0), sphere = NJ_ARG_REF(args, 3);
    nj_s4 shading = NJ_ARG_INT(args, 1);

    if ((shading & ~1) != 0) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "Effect3D shading");
    }
    if (sphere && m3_get(vm, sphere, "_blend")) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "Effect3D sphere map");
    }
    m3_set(vm, self, "_sh", shading);
    m3_set_ref(vm, self, "_sph", "L" NJ_C_TEX ";", sphere);
    m3_set_ref(vm, self, "_lig", "L" NJ_C_LIG ";", light);
    m3_set(vm, self, "_semi", NJ_ARG_INT(args, 2) ? 1 : 0);
    return NJ_OK;
}

NJFN(j3d_fx_set_sphere)
{
    nj_ref self = NJ_THIS(args), sphere = NJ_ARG_REF(args, 0);

    if (sphere && m3_get(vm, sphere, "_blend")) {
        return nj_throw(vm, "java/lang/IllegalArgumentException", "Effect3D sphere map");
    }
    m3_set_ref(vm, self, "_sph", "L" NJ_C_TEX ";", sphere);
    return NJ_OK;
}

NJFN(j3d_fx_get_sphere)
{
    ret->r = m3_ref(vm, NJ_THIS(args), "_sph", "L" NJ_C_TEX ";");
    return NJ_OK;
}

NJFN(j3d_fx_get_light)
{
    ret->r = m3_ref(vm, NJ_THIS(args), "_lig", "L" NJ_C_LIG ";");
    return NJ_OK;
}

NJFN(j3d_fx_get_shading)
{
    ret->i = m3_get(vm, NJ_THIS(args), "_sh") & 1;
    return NJ_OK;
}

NJFN(j3d_fx_get_threshold)
{
    nj_u4 sh = (nj_u4)m3_get(vm, NJ_THIS(args), "_sh");
    ret->i = (nj_s4)((sh >> 8) & 0xFFu);
    return NJ_OK;
}

NJFN(j3d_fx_get_threshold_high)
{
    nj_u4 sh = (nj_u4)m3_get(vm, NJ_THIS(args), "_sh");
    ret->i = (nj_s4)((sh >> 16) & 0xFFu);
    return NJ_OK;
}

NJFN(j3d_fx_get_threshold_low)
{
    nj_u4 sh = (nj_u4)m3_get(vm, NJ_THIS(args), "_sh");
    ret->i = (nj_s4)((sh >> 24) & 0xFFu);
    return NJ_OK;
}

NJFN(j3d_fx_get_semi)
{
    ret->i = m3_get(vm, NJ_THIS(args), "_semi") ? 1 : 0;
    return NJ_OK;
}

/*
 * Every J3D Graphics3D call owns no persistent Mascot Graphics3D.  Create a
 * short-lived one, bind it to the caller's Graphics, run the corresponding
 * Micro3D native (which queues model/primitive data), flush, and release.
 * The temporary object is rooted because bind/figure/flush can allocate.
 */
static nj_status j3d_bridge(nj_vm *vm, nj_thread *th, const nj_value *args,
                            nj_native_fn op, int argc, int do_flush)
{
    nj_ref g = NJ_THIS(args), tmp;
    nj_u4 mark;
    nj_value bindv[2] = {0};
    nj_value inner[12] = {0};
    nj_value fl[1] = {0};
    nj_value rel[2] = {0};
    nj_value dummy = {0};
    nj_status st;
    int i;

    if (!g) {
        return nj_throw(vm, "java/lang/NullPointerException", "Graphics");
    }
    if (argc > 11) {
        return NJ_ERR;
    }
    mark = nj_root_mark(vm);
    tmp = nj_object_new(vm, NJ_C_G3D);
    if (!tmp) {
        nj_root_release(vm, mark);
        return NJ_ERR;
    }
    tmp = nj_root(vm, tmp);
    bindv[0].r = tmp;
    bindv[1].r = g;
    st = mascot_scene_bind(vm, th, &bindv[1], &dummy);
    if (st != NJ_OK) {
        nj_root_release(vm, mark);
        return st;
    }
    inner[0].r = tmp;
    for (i = 0; i < argc; i++) {
        inner[i + 1] = args[i];
    }
    st = op(vm, th, &inner[1], &dummy);
    if (st == NJ_OK && do_flush) {
        fl[0].r = tmp;
        st = mascot_scene_flush(vm, th, &fl[1], &dummy);
    }
    if (st == NJ_OK) {
        rel[0].r = tmp;
        rel[1].r = g;
        st = mascot_scene_release(vm, th, &rel[1], &dummy);
    }
    nj_root_release(vm, mark);
    return st;
}

NJFN(j3d_gfx_draw_command_list)
{
    return j3d_bridge(vm, th, args, mascot_cmd_draw_list, 6, 1);
}

NJFN(j3d_gfx_draw_command_list_array)
{
    return j3d_bridge(vm, th, args, mascot_cmd_draw_list_array, 6, 1);
}

NJFN(j3d_gfx_draw_figure)
{
    return j3d_bridge(vm, th, args, mascot_scene_draw_figure, 5, 0);
}

NJFN(j3d_gfx_flush)
{
    (void)vm;
    (void)th;
    (void)args;
    (void)ret;
    return NJ_OK;
}

NJFN(j3d_gfx_render_figure)
{
    return j3d_bridge(vm, th, args, mascot_scene_figure, 5, 1);
}

NJFN(j3d_gfx_render_primitives)
{
    return j3d_bridge(vm, th, args, mascot_g3d_renderPrimitives, 11, 1);
}

/* ------------------------------------------------------------------ */
/* Static constants (late init)                                       */
/* ------------------------------------------------------------------ */

typedef struct j3d_int_constant {
    const char *name;
    nj_s4 value;
} j3d_int_constant;

static const j3d_int_constant j3d_g3d_constants[] = {
    { "COMMAND_AFFINE_INDEX", -2030043136 },
    { "COMMAND_AMBIENT_LIGHT", -1610612736 },
    { "COMMAND_ATTRIBUTE", -2097152000 },
    { "COMMAND_CENTER", -2063597568 },
    { "COMMAND_CLIP", -2080374784 },
    { "COMMAND_DIRECTION_LIGHT", -1593835520 },
    { "COMMAND_END", (nj_s4)0x80000000u },
    { "COMMAND_FLUSH", -2113929216 },
    { "COMMAND_LIST_VERSION_1_0", -33554431 },
    { "COMMAND_NOP", -2130706432 },
    { "COMMAND_PARALLEL_SCALE", -1879048192 },
    { "COMMAND_PARALLEL_SIZE", -1862270976 },
    { "COMMAND_PERSPECTIVE_FOV", -1845493760 },
    { "COMMAND_PERSPECTIVE_WH", -1828716544 },
    { "COMMAND_TEXTURE_INDEX", -2046820352 },
    { "COMMAND_THRESHOLD", -1358954496 },
    { "ENV_ATTR_LIGHTING", 1 },
    { "ENV_ATTR_SEMI_TRANSPARENT", 8 },
    { "ENV_ATTR_SPHERE_MAP", 2 },
    { "ENV_ATTR_TOON_SHADING", 4 },
    { "PATTR_BLEND_ADD", 64 },
    { "PATTR_BLEND_HALF", 32 },
    { "PATTR_BLEND_NORMAL", 0 },
    { "PATTR_BLEND_SUB", 96 },
    { "PATTR_COLORKEY", 16 },
    { "PATTR_LIGHTING", 1 },
    { "PATTR_SPHERE_MAP", 2 },
    { "PDATA_COLOR_NONE", 0 },
    { "PDATA_COLOR_PER_COMMAND", 1024 },
    { "PDATA_COLOR_PER_FACE", 2048 },
    { "PDATA_NORMAL_NONE", 0 },
    { "PDATA_NORMAL_PER_FACE", 512 },
    { "PDATA_NORMAL_PER_VERTEX", 768 },
    { "PDATA_POINT_SPRITE_PARAMS_PER_CMD", 4096 },
    { "PDATA_POINT_SPRITE_PARAMS_PER_FACE", 8192 },
    { "PDATA_POINT_SPRITE_PARAMS_PER_VERTEX", 12288 },
    { "PDATA_TEXURE_COORD", 12288 },
    { "PDATA_TEXURE_COORD_NONE", 0 },
    { "POINT_SPRITE_LOCAL_SIZE", 0 },
    { "POINT_SPRITE_NO_PERS", 2 },
    { "POINT_SPRITE_PERSPECTIVE", 0 },
    { "POINT_SPRITE_PIXEL_SIZE", 1 },
    { "PRIMITIVE_LINES", 33554432 },
    { "PRIMITIVE_POINT_SPRITES", 83886080 },
    { "PRIMITIVE_POINTS", 16777216 },
    { "PRIMITIVE_QUADS", 67108864 },
    { "PRIMITIVE_TRIANGLES", 50331648 }
};

static void j3d_const_int(nj_vm *vm, const char *cls, const char *name,
                          nj_s4 value)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "I", 1);

    if (f) {
        nj_field_write_int(vm, NULL, f, value);
    }
}

nj_status nj_mascot_late_init(nj_vm *vm)
{
    nj_u4 i;

    if (!vm) {
        return NJ_ERR;
    }
    j3d_const_int(vm, J3D_C_FX, "NORMAL_SHADING", 0);
    j3d_const_int(vm, J3D_C_FX, "TOON_SHADING", 1);
    for (i = 0; i < (nj_u4)(sizeof(j3d_g3d_constants) / sizeof(j3d_g3d_constants[0])); i++) {
        j3d_const_int(vm, J3D_C_G3D, j3d_g3d_constants[i].name,
                      j3d_g3d_constants[i].value);
    }
    return NJ_OK;
}
