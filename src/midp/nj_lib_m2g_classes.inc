/*
 * nano_j2me - src/midp/nj_lib_m2g_classes.inc
 *
 * Built-in class and native tables for JSR-226 (M2G SVG) and the small
 * DOM/SVG interface surface it exposes.
 */

#define M2G_PUB      NJ_ACC_PUBLIC
#define M2G_STATIC   (NJ_ACC_PUBLIC | NJ_ACC_STATIC)
#define M2G_ABSTRACT (NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
#define M2G_IFACE    (NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT)
#define M2G_IFACE_FN (NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
#define M2G_FINAL_I  (NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL)

#define D_EVT_LISTENER "Lorg/w3c/dom/events/EventListener;"
#define D_EVT_TARGET   "Lorg/w3c/dom/events/EventTarget;"
#define D_EXT_HANDLER  "Ljavax/microedition/m2g/ExternalResourceHandler;"
#define D_SVG_EVT      "Ljavax/microedition/m2g/SVGEventListener;"
#define D_SVG_ANIMATOR "Ljavax/microedition/m2g/SVGAnimator;"
#define D_SVG_MATRIX   "Lorg/w3c/dom/svg/SVGMatrix;"
#define D_SVG_RECT     "Lorg/w3c/dom/svg/SVGRect;"
#define D_SVG_PATH     "Lorg/w3c/dom/svg/SVGPath;"
#define D_SVG_POINT    "Lorg/w3c/dom/svg/SVGPoint;"
#define D_SVG_RGB      "Lorg/w3c/dom/svg/SVGRGBColor;"
#define D_GRAPHICS     "Ljavax/microedition/lcdui/Graphics;"

/* ------------------------------------------------------------------ */
/* DOM / event interface method tables                                 */
/* ------------------------------------------------------------------ */
static const nj_builtin_method m2g_external_methods[] = {
    M("requestResource", "(Ljavax/microedition/m2g/ScalableImage;Ljava/lang/String;)V",
      M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svglistener_methods[] = {
    M("keyPressed", "(I)V", M2G_IFACE_FN),
    M("keyReleased", "(I)V", M2G_IFACE_FN),
    M("pointerPressed", "(II)V", M2G_IFACE_FN),
    M("pointerReleased", "(II)V", M2G_IFACE_FN),
    M("hideNotify", "()V", M2G_IFACE_FN),
    M("showNotify", "()V", M2G_IFACE_FN),
    M("sizeChanged", "(II)V", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_node_methods[] = {
    M("getNamespaceURI", "()Ljava/lang/String;", M2G_IFACE_FN),
    M("getLocalName", "()Ljava/lang/String;", M2G_IFACE_FN),
    M("getParentNode", "()Lorg/w3c/dom/Node;", M2G_IFACE_FN),
    M("appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_IFACE_FN),
    M("removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_IFACE_FN),
    M("insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;",
      M2G_IFACE_FN)
};

static const nj_builtin_method m2g_document_methods[] = {
    M("createElementNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
      M2G_IFACE_FN),
    M("getDocumentElement", "()Lorg/w3c/dom/Element;", M2G_IFACE_FN),
    M("getElementById", "(Ljava/lang/String;)Lorg/w3c/dom/Element;", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_event_methods[] = {
    M("getCurrentTarget", "()Lorg/w3c/dom/events/EventTarget;", M2G_IFACE_FN),
    M("getType", "()Ljava/lang/String;", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_eventlistener_methods[] = {
    M("handleEvent", "(Lorg/w3c/dom/events/Event;)V", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_eventtarget_methods[] = {
    M("addEventListener",
      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", M2G_IFACE_FN),
    M("removeEventListener",
      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgelement_methods[] = {
    M("setId", "(Ljava/lang/String;)V", M2G_IFACE_FN),
    M("getId", "()Ljava/lang/String;", M2G_IFACE_FN),
    M("getFirstElementChild", "()Lorg/w3c/dom/Element;", M2G_IFACE_FN),
    M("getNextElementSibling", "()Lorg/w3c/dom/Element;", M2G_IFACE_FN),
    M("getTrait", "(Ljava/lang/String;)Ljava/lang/String;", M2G_IFACE_FN),
    M("getTraitNS", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
      M2G_IFACE_FN),
    M("getFloatTrait", "(Ljava/lang/String;)F", M2G_IFACE_FN),
    M("getMatrixTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGMatrix;",
      M2G_IFACE_FN),
    M("getRectTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRect;",
      M2G_IFACE_FN),
    M("getPathTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGPath;",
      M2G_IFACE_FN),
    M("getRGBColorTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRGBColor;",
      M2G_IFACE_FN),
    M("setTrait", "(Ljava/lang/String;Ljava/lang/String;)V", M2G_IFACE_FN),
    M("setTraitNS", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
      M2G_IFACE_FN),
    M("setFloatTrait", "(Ljava/lang/String;F)V", M2G_IFACE_FN),
    M("setMatrixTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGMatrix;)V",
      M2G_IFACE_FN),
    M("setRectTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRect;)V",
      M2G_IFACE_FN),
    M("setPathTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V",
      M2G_IFACE_FN),
    M("setRGBColorTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRGBColor;)V",
      M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svglocatable_methods[] = {
    M("getBBox", "()Lorg/w3c/dom/svg/SVGRect;", M2G_IFACE_FN),
    M("getScreenCTM", "()Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN),
    M("getScreenBBox", "()Lorg/w3c/dom/svg/SVGRect;", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svganimation_methods[] = {
    M("beginElementAt", "(F)V", M2G_IFACE_FN),
    M("endElementAt", "(F)V", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgsvg_methods[] = {
    M("setCurrentScale", "(F)V", M2G_IFACE_FN),
    M("getCurrentScale", "()F", M2G_IFACE_FN),
    M("setCurrentRotate", "(F)V", M2G_IFACE_FN),
    M("getCurrentRotate", "()F", M2G_IFACE_FN),
    M("getCurrentTranslate", "()Lorg/w3c/dom/svg/SVGPoint;", M2G_IFACE_FN),
    M("getCurrentTime", "()F", M2G_IFACE_FN),
    M("setCurrentTime", "(F)V", M2G_IFACE_FN),
    M("createSVGMatrixComponents",
      "(FFFFFF)Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN),
    M("createSVGRect", "()Lorg/w3c/dom/svg/SVGRect;", M2G_IFACE_FN),
    M("createSVGPath", "()Lorg/w3c/dom/svg/SVGPath;", M2G_IFACE_FN),
    M("createSVGRGBColor", "(III)Lorg/w3c/dom/svg/SVGRGBColor;", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgmatrix_methods[] = {
    M("getComponent", "(I)F", M2G_IFACE_FN),
    M("mMultiply", "(Lorg/w3c/dom/svg/SVGMatrix;)Lorg/w3c/dom/svg/SVGMatrix;",
      M2G_IFACE_FN),
    M("inverse", "()Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN),
    M("mTranslate", "(FF)Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN),
    M("mScale", "(F)Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN),
    M("mRotate", "(F)Lorg/w3c/dom/svg/SVGMatrix;", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgpath_iface_methods[] = {
    M("getNumberOfSegments", "()I", M2G_IFACE_FN),
    M("getSegment", "(I)S", M2G_IFACE_FN),
    M("getSegmentParam", "(II)F", M2G_IFACE_FN),
    M("moveTo", "(FF)V", M2G_IFACE_FN),
    M("lineTo", "(FF)V", M2G_IFACE_FN),
    M("quadTo", "(FFFF)V", M2G_IFACE_FN),
    M("curveTo", "(FFFFFF)V", M2G_IFACE_FN),
    M("close", "()V", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgpoint_methods[] = {
    M("setX", "(F)V", M2G_IFACE_FN),
    M("setY", "(F)V", M2G_IFACE_FN),
    M("getX", "()F", M2G_IFACE_FN),
    M("getY", "()F", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgrect_methods[] = {
    M("setX", "(F)V", M2G_IFACE_FN),
    M("setY", "(F)V", M2G_IFACE_FN),
    M("setWidth", "(F)V", M2G_IFACE_FN),
    M("setHeight", "(F)V", M2G_IFACE_FN),
    M("getX", "()F", M2G_IFACE_FN),
    M("getY", "()F", M2G_IFACE_FN),
    M("getWidth", "()F", M2G_IFACE_FN),
    M("getHeight", "()F", M2G_IFACE_FN)
};

static const nj_builtin_method m2g_svgrgb_methods[] = {
    M("getRed", "()I", M2G_IFACE_FN),
    M("getGreen", "()I", M2G_IFACE_FN),
    M("getBlue", "()I", M2G_IFACE_FN)
};

static const nj_builtin_field m2g_domex_fields[] = {
    F("WRONG_DOCUMENT_ERR", "S", M2G_FINAL_I),
    F("INDEX_SIZE_ERR", "S", M2G_FINAL_I),
    F("HIERARCHY_REQUEST_ERR", "S", M2G_FINAL_I),
    F("NO_MODIFICATION_ALLOWED_ERR", "S", M2G_FINAL_I),
    F("NOT_FOUND_ERR", "S", M2G_FINAL_I),
    F("NOT_SUPPORTED_ERR", "S", M2G_FINAL_I),
    F("INVALID_STATE_ERR", "S", M2G_FINAL_I),
    F("INVALID_MODIFICATION_ERR", "S", M2G_FINAL_I),
    F("INVALID_ACCESS_ERR", "S", M2G_FINAL_I),
    F("TYPE_MISMATCH_ERR", "S", M2G_FINAL_I),
    F("code", "S", NJ_ACC_PUBLIC)
};

static const nj_builtin_method m2g_domex_methods[] = {
    M("<init>", "(SLjava/lang/String;)V", M2G_PUB)
};

static const nj_builtin_field m2g_svgex_fields[] = {
    F("code", "S", NJ_ACC_PUBLIC),
    F("SVG_INVALID_VALUE_ERR", "S", M2G_FINAL_I),
    F("SVG_MATRIX_NOT_INVERTABLE", "S", M2G_FINAL_I)
};

static const nj_builtin_method m2g_svgex_methods[] = {
    M("<init>", "(SLjava/lang/String;)V", M2G_PUB)
};

static const nj_builtin_field m2g_svgpath_fields[] = {
    F("MOVE_TO", "S", M2G_FINAL_I),
    F("LINE_TO", "S", M2G_FINAL_I),
    F("CURVE_TO", "S", M2G_FINAL_I),
    F("QUAD_TO", "S", M2G_FINAL_I),
    F("CLOSE", "S", M2G_FINAL_I)
};

/* ------------------------------------------------------------------ */
/* M2G public classes                                                  */
/* ------------------------------------------------------------------ */
static const nj_builtin_method m2g_sg_methods[] = {
    M("<init>", "()V", 0),
    M("bindTarget", "(Ljava/lang/Object;)V", M2G_PUB),
    M("releaseTarget", "()V", M2G_PUB),
    M("render", "(IILjavax/microedition/m2g/ScalableImage;)V", M2G_PUB),
    M("setRenderingQuality", "(I)V", M2G_PUB),
    M("setTransparency", "(F)V", M2G_PUB),
    M("createInstance", "()Ljavax/microedition/m2g/ScalableGraphics;", M2G_STATIC)
};

static const nj_builtin_field m2g_sg_fields[] = {
    F("RENDERING_QUALITY_LOW", "I", M2G_FINAL_I),
    F("RENDERING_QUALITY_HIGH", "I", M2G_FINAL_I),
    F("_target", "Ljava/lang/Object;", 0),
    F("_quality", "I", 0),
    F("_alpha", "F", 0)
};

static const nj_builtin_method m2g_simage_methods[] = {
    M("<init>", "()V", NJ_ACC_PROTECTED),
    M("createImage",
      "(Ljava/io/InputStream;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
      M2G_STATIC),
    M("createImage",
      "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
      M2G_STATIC),
    M("setViewportWidth", "(I)V", M2G_ABSTRACT),
    M("setViewportHeight", "(I)V", M2G_ABSTRACT),
    M("getViewportWidth", "()I", M2G_ABSTRACT),
    M("getViewportHeight", "()I", M2G_ABSTRACT),
    M("requestCompleted", "(Ljava/lang/String;Ljava/io/InputStream;)V", M2G_ABSTRACT)
};

static const nj_builtin_method m2g_svgimage_methods[] = {
    M("<init>", "()V", NJ_ACC_PROTECTED),
    M("getDocument", "()Lorg/w3c/dom/Document;", M2G_PUB),
    M("createEmptyImage",
      "(Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/SVGImage;",
      M2G_STATIC),
    M("dispatchMouseEvent", "(Ljava/lang/String;II)V", M2G_PUB),
    M("activate", "()V", M2G_PUB),
    M("focusOn", "(Lorg/w3c/dom/svg/SVGElement;)V", M2G_PUB),
    M("incrementTime", "(F)V", M2G_PUB),
    M("setViewportWidth", "(I)V", M2G_PUB),
    M("setViewportHeight", "(I)V", M2G_PUB),
    M("getViewportWidth", "()I", M2G_PUB),
    M("getViewportHeight", "()I", M2G_PUB),
    M("requestCompleted", "(Ljava/lang/String;Ljava/io/InputStream;)V", M2G_PUB)
};

static const nj_builtin_field m2g_svgimage_fields[] = {
    F("_p", "J", 0),
    F("_cache", "[Ljava/lang/Object;", 0),
    F("_cacheN", "I", 0),
    F("_handler", "Ljavax/microedition/m2g/ExternalResourceHandler;", 0),
    F("_base", "Ljava/lang/String;", 0),
    F("_anim", "Ljavax/microedition/m2g/SVGAnimator;", 0)
};

static const nj_builtin_method m2g_svganimator_methods[] = {
    M("<init>", "()V", M2G_PUB),
    M("createAnimator",
      "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
      M2G_STATIC),
    M("createAnimator",
      "(Ljavax/microedition/m2g/SVGImage;Ljava/lang/String;)Ljavax/microedition/m2g/SVGAnimator;",
      M2G_STATIC),
    M("setSVGEventListener", "(Ljavax/microedition/m2g/SVGEventListener;)V",
      M2G_ABSTRACT),
    M("setTimeIncrement", "(F)V", M2G_ABSTRACT),
    M("getTimeIncrement", "()F", M2G_ABSTRACT),
    M("play", "()V", M2G_ABSTRACT),
    M("pause", "()V", M2G_ABSTRACT),
    M("stop", "()V", M2G_ABSTRACT),
    M("getTargetComponent", "()Ljava/lang/Object;", M2G_ABSTRACT),
    M("invokeAndWait", "(Ljava/lang/Runnable;)V", M2G_ABSTRACT),
    M("invokeLater", "(Ljava/lang/Runnable;)V", M2G_ABSTRACT)
};

/* ------------------------------------------------------------------ */
/* Concrete implementation classes                                     */
/* ------------------------------------------------------------------ */
static const nj_builtin_field m2g_matrix_fields[] = { F("_p", "J", 0) };
static const nj_builtin_method m2g_matrix_methods[] = {
    M("getComponent", "(I)F", M2G_PUB),
    M("mMultiply", "(Lorg/w3c/dom/svg/SVGMatrix;)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("inverse", "()Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("mTranslate", "(FF)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("mScale", "(F)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("mRotate", "(F)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB)
};

static const nj_builtin_field m2g_path_fields[] = { F("_p", "J", 0) };
static const nj_builtin_method m2g_path_methods[] = {
    M("getNumberOfSegments", "()I", M2G_PUB),
    M("getSegment", "(I)S", M2G_PUB),
    M("getSegmentParam", "(II)F", M2G_PUB),
    M("moveTo", "(FF)V", M2G_PUB),
    M("lineTo", "(FF)V", M2G_PUB),
    M("quadTo", "(FFFF)V", M2G_PUB),
    M("curveTo", "(FFFFFF)V", M2G_PUB),
    M("close", "()V", M2G_PUB)
};

static const nj_builtin_field m2g_point_fields[] = { F("_p", "J", 0) };
static const nj_builtin_method m2g_point_methods[] = {
    M("setX", "(F)V", M2G_PUB),
    M("setY", "(F)V", M2G_PUB),
    M("getX", "()F", M2G_PUB),
    M("getY", "()F", M2G_PUB)
};

static const nj_builtin_field m2g_rect_fields[] = { F("_p", "J", 0) };
static const nj_builtin_method m2g_rect_methods[] = {
    M("setX", "(F)V", M2G_PUB),
    M("setY", "(F)V", M2G_PUB),
    M("setWidth", "(F)V", M2G_PUB),
    M("setHeight", "(F)V", M2G_PUB),
    M("getX", "()F", M2G_PUB),
    M("getY", "()F", M2G_PUB),
    M("getWidth", "()F", M2G_PUB),
    M("getHeight", "()F", M2G_PUB)
};

static const nj_builtin_field m2g_color_fields[] = {
    F("r", "I", 0), F("g", "I", 0), F("b", "I", 0)
};
static const nj_builtin_method m2g_color_methods[] = {
    M("getRed", "()I", M2G_PUB),
    M("getGreen", "()I", M2G_PUB),
    M("getBlue", "()I", M2G_PUB)
};

static const nj_builtin_field m2g_event_fields[] = {
    F("type", "Ljava/lang/String;", 0),
    F("target", "Lorg/w3c/dom/events/EventTarget;", 0)
};
static const nj_builtin_method m2g_eventimpl_methods[] = {
    M("getCurrentTarget", "()Lorg/w3c/dom/events/EventTarget;", M2G_PUB),
    M("getType", "()Ljava/lang/String;", M2G_PUB)
};

static const nj_builtin_method m2g_nodeimpl_methods[] = {
    M("getNamespaceURI", "()Ljava/lang/String;", M2G_PUB),
    M("getLocalName", "()Ljava/lang/String;", M2G_PUB),
    M("getParentNode", "()Lorg/w3c/dom/Node;", M2G_PUB),
    M("appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("addEventListener", "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", M2G_PUB),
    M("removeEventListener", "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", M2G_PUB),
    M("setId", "(Ljava/lang/String;)V", M2G_PUB),
    M("getId", "()Ljava/lang/String;", M2G_PUB),
    M("getFirstElementChild", "()Lorg/w3c/dom/Element;", M2G_PUB),
    M("getNextElementSibling", "()Lorg/w3c/dom/Element;", M2G_PUB),
    M("getTrait", "(Ljava/lang/String;)Ljava/lang/String;", M2G_PUB),
    M("getTraitNS", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", M2G_PUB),
    M("getFloatTrait", "(Ljava/lang/String;)F", M2G_PUB),
    M("getMatrixTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("getRectTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRect;", M2G_PUB),
    M("getPathTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGPath;", M2G_PUB),
    M("getRGBColorTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRGBColor;", M2G_PUB),
    M("setTrait", "(Ljava/lang/String;Ljava/lang/String;)V", M2G_PUB),
    M("setTraitNS", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", M2G_PUB),
    M("setFloatTrait", "(Ljava/lang/String;F)V", M2G_PUB),
    M("setMatrixTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGMatrix;)V", M2G_PUB),
    M("setRectTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRect;)V", M2G_PUB),
    M("setPathTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V", M2G_PUB),
    M("setRGBColorTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRGBColor;)V", M2G_PUB),
    M("getBBox", "()Lorg/w3c/dom/svg/SVGRect;", M2G_PUB),
    M("getScreenCTM", "()Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("getScreenBBox", "()Lorg/w3c/dom/svg/SVGRect;", M2G_PUB),
    M("getCurrentScale", "()F", M2G_PUB),
    M("setCurrentScale", "(F)V", M2G_PUB),
    M("getCurrentRotate", "()F", M2G_PUB),
    M("setCurrentRotate", "(F)V", M2G_PUB),
    M("getCurrentTranslate", "()Lorg/w3c/dom/svg/SVGPoint;", M2G_PUB),
    M("getCurrentTime", "()F", M2G_PUB),
    M("setCurrentTime", "(F)V", M2G_PUB),
    M("createSVGMatrixComponents", "(FFFFFF)Lorg/w3c/dom/svg/SVGMatrix;", M2G_PUB),
    M("createSVGRect", "()Lorg/w3c/dom/svg/SVGRect;", M2G_PUB),
    M("createSVGPath", "()Lorg/w3c/dom/svg/SVGPath;", M2G_PUB),
    M("createSVGRGBColor", "(III)Lorg/w3c/dom/svg/SVGRGBColor;", M2G_PUB),
    M("beginElementAt", "(F)V", M2G_PUB),
    M("endElementAt", "(F)V", M2G_PUB)
};
static const nj_builtin_field m2g_nodeimpl_fields[] = {
    F("_p", "J", 0),
    F("_owner", "Ljavax/microedition/m2g/SVGImage;", 0),
    F("listeners", "[Ljava/lang/Object;", 0),
    F("listenerCount", "I", 0)
};

static const nj_builtin_method m2g_docimpl_methods[] = {
    M("getNamespaceURI", "()Ljava/lang/String;", M2G_PUB),
    M("getLocalName", "()Ljava/lang/String;", M2G_PUB),
    M("getParentNode", "()Lorg/w3c/dom/Node;", M2G_PUB),
    M("appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", M2G_PUB),
    M("createElementNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;", M2G_PUB),
    M("getDocumentElement", "()Lorg/w3c/dom/Element;", M2G_PUB),
    M("getElementById", "(Ljava/lang/String;)Lorg/w3c/dom/Element;", M2G_PUB)
};
static const nj_builtin_field m2g_docimpl_fields[] = {
    F("_p", "J", 0),
    F("_owner", "Ljavax/microedition/m2g/SVGImage;", 0)
};

static const nj_builtin_field m2g_animimpl_fields[] = {
    F("_image", "Ljavax/microedition/m2g/SVGImage;", 0),
    F("_canvas", "Ljava/lang/Object;", 0),
    F("_listener", "Ljavax/microedition/m2g/SVGEventListener;", 0),
    F("_state", "I", 0),
    F("_timeInc", "F", 0),
    F("_timer", "Ljava/util/Timer;", 0),
    F("_task", "Ljava/lang/Object;", 0),
    F("_queue", "Ljava/util/Vector;", 0)
};
static const nj_builtin_method m2g_animimpl_methods[] = {
    M("setSVGEventListener", "(Ljavax/microedition/m2g/SVGEventListener;)V", M2G_PUB),
    M("setTimeIncrement", "(F)V", M2G_PUB),
    M("getTimeIncrement", "()F", M2G_PUB),
    M("play", "()V", M2G_PUB),
    M("pause", "()V", M2G_PUB),
    M("stop", "()V", M2G_PUB),
    M("getTargetComponent", "()Ljava/lang/Object;", M2G_PUB),
    M("invokeAndWait", "(Ljava/lang/Runnable;)V", M2G_PUB),
    M("invokeLater", "(Ljava/lang/Runnable;)V", M2G_PUB)
};

static const nj_builtin_field m2g_animtask_fields[] = {
    F("_anim", "Ljavax/microedition/m2g/SVGAnimator;", 0)
};
static const nj_builtin_method m2g_animtask_methods[] = {
    M("<init>", "(Ljavax/microedition/m2g/SVGAnimator;)V", M2G_PUB),
    M("run", "()V", M2G_PUB)
};

static const nj_builtin_field m2g_canvasimpl_fields[] = {
    F("_anim", "Ljavax/microedition/m2g/SVGAnimator;", 0)
};
static const nj_builtin_method m2g_canvasimpl_methods[] = {
    M("paint", "(Ljavax/microedition/lcdui/Graphics;)V", M2G_PUB),
    M("keyPressed", "(I)V", M2G_PUB),
    M("keyReleased", "(I)V", M2G_PUB),
    M("pointerPressed", "(II)V", M2G_PUB),
    M("pointerReleased", "(II)V", M2G_PUB),
    M("showNotify", "()V", M2G_PUB),
    M("hideNotify", "()V", M2G_PUB),
    M("sizeChanged", "(II)V", M2G_PUB)
};

/* ------------------------------------------------------------------ */
/* Built-in class table                                                */
/* ------------------------------------------------------------------ */
const nj_builtin_class nj_lib_m2g_classes[] = {
    { CN_EXT, NULL, M2G_IFACE, NULL, 0u,
      m2g_external_methods, NF(m2g_external_methods) },
    { CN_SVGEL, NULL, M2G_IFACE, NULL, 0u,
      m2g_svglistener_methods, NF(m2g_svglistener_methods) },
    { CN_NODE, NULL, M2G_IFACE, NULL, 0u,
      m2g_node_methods, NF(m2g_node_methods) },
    { CN_ELEMENT, CN_NODE, M2G_IFACE, NULL, 0u,
      NULL, 0u },
    { CN_DOCUMENT, CN_NODE, M2G_IFACE, NULL, 0u,
      m2g_document_methods, NF(m2g_document_methods) },
    { CN_DOMEX, "java/lang/RuntimeException", M2G_PUB,
      m2g_domex_fields, NF(m2g_domex_fields),
      m2g_domex_methods, NF(m2g_domex_methods) },
    { CN_EVENT, NULL, M2G_IFACE, NULL, 0u,
      m2g_event_methods, NF(m2g_event_methods) },
    { CN_EVENTLISTENER, NULL, M2G_IFACE, NULL, 0u,
      m2g_eventlistener_methods, NF(m2g_eventlistener_methods) },
    { CN_EVENTTARGET, NULL, M2G_IFACE, NULL, 0u,
      m2g_eventtarget_methods, NF(m2g_eventtarget_methods) },
    { CN_SVGELEMENT, CN_ELEMENT, M2G_IFACE, NULL, 0u,
      m2g_svgelement_methods, NF(m2g_svgelement_methods) },
    { CN_SVGLOCATABLE, CN_SVGELEMENT, M2G_IFACE, NULL, 0u,
      m2g_svglocatable_methods, NF(m2g_svglocatable_methods) },
    { CN_SVGANIM, CN_SVGELEMENT, M2G_IFACE, NULL, 0u,
      m2g_svganimation_methods, NF(m2g_svganimation_methods) },
    { CN_SVGSVG, CN_SVGLOCATABLE, M2G_IFACE, NULL, 0u,
      m2g_svgsvg_methods, NF(m2g_svgsvg_methods) },
    { CN_SVGEX, "java/lang/RuntimeException", M2G_PUB,
      m2g_svgex_fields, NF(m2g_svgex_fields),
      m2g_svgex_methods, NF(m2g_svgex_methods) },
    { CN_SVGMATRIX, NULL, M2G_IFACE, NULL, 0u,
      m2g_svgmatrix_methods, NF(m2g_svgmatrix_methods) },
    { CN_SVGPATH, NULL, M2G_IFACE, m2g_svgpath_fields, NF(m2g_svgpath_fields),
      m2g_svgpath_iface_methods, NF(m2g_svgpath_iface_methods) },
    { CN_SVGPOINT, NULL, M2G_IFACE, NULL, 0u,
      m2g_svgpoint_methods, NF(m2g_svgpoint_methods) },
    { CN_SVGRECT, NULL, M2G_IFACE, NULL, 0u,
      m2g_svgrect_methods, NF(m2g_svgrect_methods) },
    { CN_SVGRGB, NULL, M2G_IFACE, NULL, 0u,
      m2g_svgrgb_methods, NF(m2g_svgrgb_methods) },

    { CN_SGRAPH, "java/lang/Object", M2G_PUB,
      m2g_sg_fields, NF(m2g_sg_fields),
      m2g_sg_methods, NF(m2g_sg_methods) },
    { CN_SIMAGE, "java/lang/Object", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT,
      NULL, 0u, m2g_simage_methods, NF(m2g_simage_methods) },
    { CN_SVGIMAGE, CN_SIMAGE, M2G_PUB,
      m2g_svgimage_fields, NF(m2g_svgimage_fields),
      m2g_svgimage_methods, NF(m2g_svgimage_methods) },
    { CN_SVGANIMATOR, "java/lang/Object", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT,
      NULL, 0u, m2g_svganimator_methods, NF(m2g_svganimator_methods) },

    { CN_MATRIXIMPL, CN_SVGMATRIX, M2G_PUB,
      m2g_matrix_fields, NF(m2g_matrix_fields),
      m2g_matrix_methods, NF(m2g_matrix_methods) },
    { CN_PATHIMPL, CN_SVGPATH, M2G_PUB,
      m2g_path_fields, NF(m2g_path_fields),
      m2g_path_methods, NF(m2g_path_methods) },
    { CN_POINTIMPL, CN_SVGPOINT, M2G_PUB,
      m2g_point_fields, NF(m2g_point_fields),
      m2g_point_methods, NF(m2g_point_methods) },
    { CN_RECTIMPL, CN_SVGRECT, M2G_PUB,
      m2g_rect_fields, NF(m2g_rect_fields),
      m2g_rect_methods, NF(m2g_rect_methods) },
    { CN_COLORIMPL, CN_SVGRGB, M2G_PUB,
      m2g_color_fields, NF(m2g_color_fields),
      m2g_color_methods, NF(m2g_color_methods) },
    { CN_EVENTIMPL, CN_EVENT, M2G_PUB,
      m2g_event_fields, NF(m2g_event_fields),
      m2g_eventimpl_methods, NF(m2g_eventimpl_methods) },
    { CN_NODEIMPL, CN_SVGELEMENT, M2G_PUB,
      m2g_nodeimpl_fields, NF(m2g_nodeimpl_fields),
      m2g_nodeimpl_methods, NF(m2g_nodeimpl_methods) },
    { CN_SVGLOCIMPL, CN_NODEIMPL, M2G_PUB, NULL, 0u, NULL, 0u },
    { CN_SVGSVGIMPL, CN_NODEIMPL, M2G_PUB, NULL, 0u, NULL, 0u },
    { CN_SVG_ANIMIMPL, CN_NODEIMPL, M2G_PUB, NULL, 0u, NULL, 0u },
    { CN_DOCIMPL, CN_DOCUMENT, M2G_PUB,
      m2g_docimpl_fields, NF(m2g_docimpl_fields),
      m2g_docimpl_methods, NF(m2g_docimpl_methods) },
    { CN_ANIMIMPL, CN_SVGANIMATOR, M2G_PUB,
      m2g_animimpl_fields, NF(m2g_animimpl_fields),
      m2g_animimpl_methods, NF(m2g_animimpl_methods) },
    { CN_ANIMTASK, "java/util/TimerTask", M2G_PUB,
      m2g_animtask_fields, NF(m2g_animtask_fields),
      m2g_animtask_methods, NF(m2g_animtask_methods) },
    { CN_CANVASIMPL, CN_CANVAS, M2G_PUB,
      m2g_canvasimpl_fields, NF(m2g_canvasimpl_fields),
      m2g_canvasimpl_methods, NF(m2g_canvasimpl_methods) }
};

const int nj_lib_m2g_class_count =
    (int)(sizeof(nj_lib_m2g_classes) / sizeof(nj_lib_m2g_classes[0]));

#define NA(cls, name, desc, fn) { cls, name, desc, fn }

const nj_native_entry nj_lib_m2g_table[] = {
    NA(CN_DOMEX, "<init>", "(SLjava/lang/String;)V", m2g_domex_init),
    NA(CN_SVGEX, "<init>", "(SLjava/lang/String;)V", m2g_svgex_init),

    NA(CN_MATRIXIMPL, "getComponent", "(I)F", m2g_mat_get_component),
    NA(CN_MATRIXIMPL, "mMultiply", "(Lorg/w3c/dom/svg/SVGMatrix;)Lorg/w3c/dom/svg/SVGMatrix;", m2g_mat_multiply),
    NA(CN_MATRIXIMPL, "inverse", "()Lorg/w3c/dom/svg/SVGMatrix;", m2g_mat_inverse),
    NA(CN_MATRIXIMPL, "mTranslate", "(FF)Lorg/w3c/dom/svg/SVGMatrix;", m2g_jmat_translate),
    NA(CN_MATRIXIMPL, "mScale", "(F)Lorg/w3c/dom/svg/SVGMatrix;", m2g_jmat_scale),
    NA(CN_MATRIXIMPL, "mRotate", "(F)Lorg/w3c/dom/svg/SVGMatrix;", m2g_jmat_rotate),
    NA(CN_PATHIMPL, "getNumberOfSegments", "()I", m2g_path_count),
    NA(CN_PATHIMPL, "getSegment", "(I)S", m2g_path_get_segment),
    NA(CN_PATHIMPL, "getSegmentParam", "(II)F", m2g_path_get_param),
    NA(CN_PATHIMPL, "moveTo", "(FF)V", m2g_path_move_to),
    NA(CN_PATHIMPL, "lineTo", "(FF)V", m2g_path_line_to),
    NA(CN_PATHIMPL, "quadTo", "(FFFF)V", m2g_path_quad_to),
    NA(CN_PATHIMPL, "curveTo", "(FFFFFF)V", m2g_path_curve_to),
    NA(CN_PATHIMPL, "close", "()V", m2g_path_close),
    NA(CN_POINTIMPL, "setX", "(F)V", m2g_pt_set_x),
    NA(CN_POINTIMPL, "setY", "(F)V", m2g_pt_set_y),
    NA(CN_POINTIMPL, "getX", "()F", m2g_pt_get_x),
    NA(CN_POINTIMPL, "getY", "()F", m2g_pt_get_y),
    NA(CN_RECTIMPL, "setX", "(F)V", m2g_rect_set_x),
    NA(CN_RECTIMPL, "setY", "(F)V", m2g_rect_set_y),
    NA(CN_RECTIMPL, "setWidth", "(F)V", m2g_rect_set_w),
    NA(CN_RECTIMPL, "setHeight", "(F)V", m2g_rect_set_h),
    NA(CN_RECTIMPL, "getX", "()F", m2g_rect_get_x),
    NA(CN_RECTIMPL, "getY", "()F", m2g_rect_get_y),
    NA(CN_RECTIMPL, "getWidth", "()F", m2g_rect_get_w),
    NA(CN_RECTIMPL, "getHeight", "()F", m2g_rect_get_h),
    NA(CN_COLORIMPL, "getRed", "()I", m2g_col_get_r),
    NA(CN_COLORIMPL, "getGreen", "()I", m2g_col_get_g),
    NA(CN_COLORIMPL, "getBlue", "()I", m2g_col_get_b),
    NA(CN_EVENTIMPL, "getCurrentTarget", "()Lorg/w3c/dom/events/EventTarget;", m2g_event_get_current_target),
    NA(CN_EVENTIMPL, "getType", "()Ljava/lang/String;", m2g_event_get_type),

    NA(CN_NODEIMPL, "getNamespaceURI", "()Ljava/lang/String;", m2g_node_namespace),
    NA(CN_NODEIMPL, "getLocalName", "()Ljava/lang/String;", m2g_node_local_name),
    NA(CN_NODEIMPL, "getParentNode", "()Lorg/w3c/dom/Node;", m2g_node_parent),
    NA(CN_NODEIMPL, "appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_append_child),
    NA(CN_NODEIMPL, "removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_remove_child),
    NA(CN_NODEIMPL, "insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_native_insert_before),
    NA(CN_NODEIMPL, "addEventListener", "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", m2g_et_add),
    NA(CN_NODEIMPL, "removeEventListener", "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V", m2g_et_remove),
    NA(CN_NODEIMPL, "getId", "()Ljava/lang/String;", m2g_el_get_id),
    NA(CN_NODEIMPL, "setId", "(Ljava/lang/String;)V", m2g_el_set_id),
    NA(CN_NODEIMPL, "getFirstElementChild", "()Lorg/w3c/dom/Element;", m2g_el_first_element_child),
    NA(CN_NODEIMPL, "getNextElementSibling", "()Lorg/w3c/dom/Element;", m2g_el_next_element_sibling),
    NA(CN_NODEIMPL, "getTrait", "(Ljava/lang/String;)Ljava/lang/String;", m2g_el_get_trait),
    NA(CN_NODEIMPL, "getTraitNS", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", m2g_el_get_trait_ns),
    NA(CN_NODEIMPL, "getFloatTrait", "(Ljava/lang/String;)F", m2g_el_get_float_trait),
    NA(CN_NODEIMPL, "getMatrixTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGMatrix;", m2g_el_get_matrix_trait),
    NA(CN_NODEIMPL, "getRectTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRect;", m2g_el_get_rect_trait),
    NA(CN_NODEIMPL, "getPathTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGPath;", m2g_el_get_path_trait),
    NA(CN_NODEIMPL, "getRGBColorTrait", "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRGBColor;", m2g_el_get_rgb_trait),
    NA(CN_NODEIMPL, "setTrait", "(Ljava/lang/String;Ljava/lang/String;)V", m2g_el_set_trait),
    NA(CN_NODEIMPL, "setTraitNS", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V", m2g_el_set_trait_ns),
    NA(CN_NODEIMPL, "setFloatTrait", "(Ljava/lang/String;F)V", m2g_el_set_float_trait),
    NA(CN_NODEIMPL, "setMatrixTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGMatrix;)V", m2g_el_set_matrix_trait),
    NA(CN_NODEIMPL, "setRectTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRect;)V", m2g_el_set_rect_trait),
    NA(CN_NODEIMPL, "setPathTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V", m2g_el_set_path_trait),
    NA(CN_NODEIMPL, "setRGBColorTrait", "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRGBColor;)V", m2g_el_set_rgb_trait),
    NA(CN_NODEIMPL, "getBBox", "()Lorg/w3c/dom/svg/SVGRect;", m2g_loc_bbox),
    NA(CN_NODEIMPL, "getScreenCTM", "()Lorg/w3c/dom/svg/SVGMatrix;", m2g_loc_screen_ctm),
    NA(CN_NODEIMPL, "getScreenBBox", "()Lorg/w3c/dom/svg/SVGRect;", m2g_loc_screen_bbox),
    NA(CN_NODEIMPL, "getCurrentScale", "()F", m2g_svg_get_scale),
    NA(CN_NODEIMPL, "setCurrentScale", "(F)V", m2g_svg_set_scale),
    NA(CN_NODEIMPL, "getCurrentRotate", "()F", m2g_svg_get_rotate),
    NA(CN_NODEIMPL, "setCurrentRotate", "(F)V", m2g_svg_set_rotate),
    NA(CN_NODEIMPL, "getCurrentTranslate", "()Lorg/w3c/dom/svg/SVGPoint;", m2g_svg_get_translate),
    NA(CN_NODEIMPL, "getCurrentTime", "()F", m2g_svg_get_time),
    NA(CN_NODEIMPL, "setCurrentTime", "(F)V", m2g_svg_set_time),
    NA(CN_NODEIMPL, "createSVGMatrixComponents", "(FFFFFF)Lorg/w3c/dom/svg/SVGMatrix;", m2g_svg_create_matrix),
    NA(CN_NODEIMPL, "createSVGRect", "()Lorg/w3c/dom/svg/SVGRect;", m2g_svg_create_rect),
    NA(CN_NODEIMPL, "createSVGPath", "()Lorg/w3c/dom/svg/SVGPath;", m2g_svg_create_path),
    NA(CN_NODEIMPL, "createSVGRGBColor", "(III)Lorg/w3c/dom/svg/SVGRGBColor;", m2g_svg_create_rgb),
    NA(CN_NODEIMPL, "beginElementAt", "(F)V", m2g_anim_element_begin),
    NA(CN_NODEIMPL, "endElementAt", "(F)V", m2g_anim_element_end),

    NA(CN_DOCIMPL, "getNamespaceURI", "()Ljava/lang/String;", m2g_node_namespace),
    NA(CN_DOCIMPL, "getLocalName", "()Ljava/lang/String;", m2g_node_local_name),
    NA(CN_DOCIMPL, "getParentNode", "()Lorg/w3c/dom/Node;", m2g_node_parent),
    NA(CN_DOCIMPL, "appendChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_append_child),
    NA(CN_DOCIMPL, "removeChild", "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_remove_child),
    NA(CN_DOCIMPL, "insertBefore", "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", m2g_node_native_insert_before),
    NA(CN_DOCIMPL, "createElementNS", "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;", m2g_doc_create_element_ns),
    NA(CN_DOCIMPL, "getDocumentElement", "()Lorg/w3c/dom/Element;", m2g_doc_get_document_element),
    NA(CN_DOCIMPL, "getElementById", "(Ljava/lang/String;)Lorg/w3c/dom/Element;", m2g_doc_native_get_element_by_id),

    NA(CN_SGRAPH, "<init>", "()V", m2g_sgraphics_init),
    NA(CN_SGRAPH, "bindTarget", "(Ljava/lang/Object;)V", m2g_sgraphics_bind_target),
    NA(CN_SGRAPH, "releaseTarget", "()V", m2g_sgraphics_release_target),
    NA(CN_SGRAPH, "render", "(IILjavax/microedition/m2g/ScalableImage;)V", m2g_sgraphics_render),
    NA(CN_SGRAPH, "setRenderingQuality", "(I)V", m2g_sgraphics_set_quality),
    NA(CN_SGRAPH, "setTransparency", "(F)V", m2g_sgraphics_set_transparency),
    NA(CN_SGRAPH, "createInstance", "()Ljavax/microedition/m2g/ScalableGraphics;", m2g_sgraphics_create_instance),
    NA(CN_SIMAGE, "<init>", "()V", m2g_simage_init),
    NA(CN_SIMAGE, "createImage", "(Ljava/io/InputStream;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;", m2g_simage_create_image_is),
    NA(CN_SIMAGE, "createImage", "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;", m2g_simage_create_image_str),
    NA(CN_SVGIMAGE, "<init>", "()V", m2g_svgimage_init),
    NA(CN_SVGIMAGE, "getDocument", "()Lorg/w3c/dom/Document;", m2g_svgimage_get_document),
    NA(CN_SVGIMAGE, "createEmptyImage", "(Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/SVGImage;", m2g_svgimage_empty),
    NA(CN_SVGIMAGE, "dispatchMouseEvent", "(Ljava/lang/String;II)V", m2g_svgimage_dispatch_mouse),
    NA(CN_SVGIMAGE, "activate", "()V", m2g_svgimage_activate),
    NA(CN_SVGIMAGE, "focusOn", "(Lorg/w3c/dom/svg/SVGElement;)V", m2g_svgimage_focus_on),
    NA(CN_SVGIMAGE, "incrementTime", "(F)V", m2g_svgimage_increment_time),
    NA(CN_SVGIMAGE, "setViewportWidth", "(I)V", m2g_svgimage_set_width),
    NA(CN_SVGIMAGE, "setViewportHeight", "(I)V", m2g_svgimage_set_height),
    NA(CN_SVGIMAGE, "getViewportWidth", "()I", m2g_svgimage_get_width),
    NA(CN_SVGIMAGE, "getViewportHeight", "()I", m2g_svgimage_get_height),
    NA(CN_SVGIMAGE, "requestCompleted", "(Ljava/lang/String;Ljava/io/InputStream;)V", m2g_svgimage_request_completed),
    NA(CN_SVGANIMATOR, "<init>", "()V", m2g_svganimator_init),
    NA(CN_SVGANIMATOR, "createAnimator", "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;", m2g_svganimator_create1),
    NA(CN_SVGANIMATOR, "createAnimator", "(Ljavax/microedition/m2g/SVGImage;Ljava/lang/String;)Ljavax/microedition/m2g/SVGAnimator;", m2g_svganimator_create2),
    NA(CN_ANIMIMPL, "setSVGEventListener", "(Ljavax/microedition/m2g/SVGEventListener;)V", m2g_anim_set_listener),
    NA(CN_ANIMIMPL, "setTimeIncrement", "(F)V", m2g_anim_set_time_inc),
    NA(CN_ANIMIMPL, "getTimeIncrement", "()F", m2g_anim_get_time_inc),
    NA(CN_ANIMIMPL, "play", "()V", m2g_anim_play),
    NA(CN_ANIMIMPL, "pause", "()V", m2g_anim_pause),
    NA(CN_ANIMIMPL, "stop", "()V", m2g_anim_stop),
    NA(CN_ANIMIMPL, "getTargetComponent", "()Ljava/lang/Object;", m2g_anim_get_component),
    NA(CN_ANIMIMPL, "invokeAndWait", "(Ljava/lang/Runnable;)V", m2g_anim_invoke),
    NA(CN_ANIMIMPL, "invokeLater", "(Ljava/lang/Runnable;)V", m2g_anim_invoke_later),
    NA(CN_ANIMTASK, "<init>", "(Ljavax/microedition/m2g/SVGAnimator;)V", m2g_animtask_init),
    NA(CN_ANIMTASK, "run", "()V", m2g_animtask_run),
    NA(CN_CANVASIMPL, "paint", "(Ljavax/microedition/lcdui/Graphics;)V", m2g_canvas_paint),
    NA(CN_CANVASIMPL, "keyPressed", "(I)V", m2g_canvas_key_pressed),
    NA(CN_CANVASIMPL, "keyReleased", "(I)V", m2g_canvas_key_released),
    NA(CN_CANVASIMPL, "pointerPressed", "(II)V", m2g_canvas_pointer_pressed),
    NA(CN_CANVASIMPL, "pointerReleased", "(II)V", m2g_canvas_pointer_released),
    NA(CN_CANVASIMPL, "showNotify", "()V", m2g_canvas_show_notify),
    NA(CN_CANVASIMPL, "hideNotify", "()V", m2g_canvas_hide_notify),
    NA(CN_CANVASIMPL, "sizeChanged", "(II)V", m2g_canvas_size_changed)
};

const int nj_lib_m2g_count =
    (int)(sizeof(nj_lib_m2g_table) / sizeof(nj_lib_m2g_table[0]));

#undef M2G_PUB
#undef M2G_STATIC
#undef M2G_ABSTRACT
#undef M2G_IFACE
#undef M2G_IFACE_FN
#undef M2G_FINAL_I
#undef NA

static void m2g_const_i(nj_vm *vm, const char *cls, const char *name, int value)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "I", 1);
    if (f) nj_field_write_int(vm, NULL, f, value);
}

static void m2g_const_s(nj_vm *vm, const char *cls, const char *name, int value)
{
    nj_field *f = nj_field_lookup(vm, cls, name, "S", 1);
    if (f) nj_field_write_int(vm, NULL, f, value);
}

static void m2g_add_iface(nj_vm *vm, const char *cls, const char *iface)
{
    nj_class *c = nj_class_lookup(vm, cls);
    nj_class *i = nj_class_lookup(vm, iface);
    if (c && i) nj_class_add_interface(vm, c, i);
}

nj_status nj_m2g_late_init(nj_vm *vm)
{
    m2g_add_iface(vm, CN_SVGELEMENT, CN_EVENTTARGET);
    m2g_add_iface(vm, CN_SVGLOCIMPL, CN_SVGLOCATABLE);
    m2g_add_iface(vm, CN_SVGSVGIMPL, CN_SVGLOCATABLE);
    m2g_add_iface(vm, CN_SVGSVGIMPL, CN_SVGSVG);
    m2g_add_iface(vm, CN_SVG_ANIMIMPL, CN_SVGANIM);

    m2g_const_s(vm, CN_DOMEX, "WRONG_DOCUMENT_ERR", DOM_WRONG_DOCUMENT_ERR);
    m2g_const_s(vm, CN_DOMEX, "INDEX_SIZE_ERR", DOM_INDEX_SIZE_ERR);
    m2g_const_s(vm, CN_DOMEX, "HIERARCHY_REQUEST_ERR", DOM_HIERARCHY_REQUEST_ERR);
    m2g_const_s(vm, CN_DOMEX, "NO_MODIFICATION_ALLOWED_ERR",
                DOM_NO_MODIFICATION_ALLOWED_ERR);
    m2g_const_s(vm, CN_DOMEX, "NOT_FOUND_ERR", DOM_NOT_FOUND_ERR);
    m2g_const_s(vm, CN_DOMEX, "NOT_SUPPORTED_ERR", DOM_NOT_SUPPORTED_ERR);
    m2g_const_s(vm, CN_DOMEX, "INVALID_STATE_ERR", DOM_INVALID_STATE_ERR);
    m2g_const_s(vm, CN_DOMEX, "INVALID_MODIFICATION_ERR",
                DOM_INVALID_MODIFICATION_ERR);
    m2g_const_s(vm, CN_DOMEX, "INVALID_ACCESS_ERR", DOM_INVALID_ACCESS_ERR);
    m2g_const_s(vm, CN_DOMEX, "TYPE_MISMATCH_ERR", DOM_TYPE_MISMATCH_ERR);
    m2g_const_s(vm, CN_SVGEX, "SVG_INVALID_VALUE_ERR", SVG_INVALID_VALUE_ERR);
    m2g_const_s(vm, CN_SVGEX, "SVG_MATRIX_NOT_INVERTABLE",
                SVG_MATRIX_NOT_INVERTABLE);
    m2g_const_s(vm, CN_SVGPATH, "MOVE_TO", 77);
    m2g_const_s(vm, CN_SVGPATH, "LINE_TO", 76);
    m2g_const_s(vm, CN_SVGPATH, "CURVE_TO", 67);
    m2g_const_s(vm, CN_SVGPATH, "QUAD_TO", 81);
    m2g_const_s(vm, CN_SVGPATH, "CLOSE", 90);
    m2g_const_i(vm, CN_SGRAPH, "RENDERING_QUALITY_LOW", 1);
    m2g_const_i(vm, CN_SGRAPH, "RENDERING_QUALITY_HIGH", 2);
    return NJ_OK;
}
