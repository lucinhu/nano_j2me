/*
 * nano_j2me - src/midp/nj_lib_rim.c
 *
 * BlackBerry/RIM compatibility surface used by corpus titles: the
 * net.rim.device.api.system listener interfaces and the small Application
 * entry point.  Most BlackBerry applications are an ordinary MIDP MIDlet
 * that also registers a RIM key/trackwheel listener; there is no RIM event
 * loop here, but the listener types and Application registration calls must
 * exist so such a title links and runs its normal LCDUI code.
 *
 * The interfaces carry the documented status constants.  add/remove listener
 * calls are no-ops: input still reaches the Canvas through MIDP.
 */
#include "nj_midp.h"

#define NJFN(name) NJ_NATIVE_FN(name)

#define NJ_C_RIM_KEYPAD  "net/rim/device/api/system/KeypadListener"
#define NJ_C_RIM_KEY     "net/rim/device/api/system/KeyListener"
#define NJ_C_RIM_WHEEL   "net/rim/device/api/system/TrackwheelListener"
#define NJ_C_RIM_GLOBAL  "net/rim/device/api/system/GlobalEventListener"
#define NJ_C_RIM_APP     "net/rim/device/api/system/Application"

/* ------------------------------------------------------------------ */
/* Application natives                                                 */
/* ------------------------------------------------------------------ */
NJFN(rim_app_init)
{
    (void)args;
    (void)ret;
    return NJ_OK;
}

NJFN(rim_app_get)
{
    nj_field *f = nj_field_lookup(vm, NJ_C_RIM_APP, "_instance",
                                  "L" NJ_C_RIM_APP ";", 1);
    nj_ref inst = f ? nj_field_read_ref(vm, NULL, f) : NULL;
    nj_u4 mark;

    if (inst) {
        ret->r = inst;
        return NJ_OK;
    }
    mark = nj_root_mark(vm);
    inst = nj_root(vm, nj_object_new(vm, NJ_C_RIM_APP));
    if (!inst) {
        nj_root_release(vm, mark);
        return nj_throw_oom(vm);
    }
    if (f) {
        nj_field_write_ref(vm, NULL, f, inst);
    }
    nj_root_release(vm, mark);
    ret->r = inst;
    return NJ_OK;
}

NJFN(rim_app_noop)
{
    (void)args;
    (void)ret;
    return NJ_OK;
}

/* Run the Runnable in place.  The reference posts it to the RIM event
 * thread; the runtime has one game thread and running it directly preserves
 * the ordering a title observes while keeping the API synchronous. */
NJFN(rim_app_invoke_later)
{
    nj_ref r = NJ_ARG_REF(args, 0);

    if (r) {
        if (nj_call(vm, r, "java/lang/Runnable", "run", "()V", NULL, NULL)
            != NJ_OK) {
            return NJ_ERR;
        }
    }
    return NJ_OK;
}

NJFN(rim_app_invoke_later_timed)
{
    nj_ref r = NJ_ARG_REF(args, 0);

    if (r) {
        if (nj_call(vm, r, "java/lang/Runnable", "run", "()V", NULL, NULL)
            != NJ_OK) {
            return NJ_ERR;
        }
    }
    ret->i = 0;
    return NJ_OK;
}

/* ------------------------------------------------------------------ */
/* Tables                                                              */
/* ------------------------------------------------------------------ */
#define M(name, desc, flags) { name, desc, flags }
#define FLD(name, desc, flags) { name, desc, flags }

static const nj_builtin_field keypad_fields[] = {
    FLD("STATUS_ALT", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_SHIFT", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_CAPS_LOCK", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_KEY_HELD_WHILE_ROLLING", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_ALT_LOCK", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_SHIFT_LEFT", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_SHIFT_RIGHT", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_NOT_FROM_KEYPAD", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_TRACKWHEEL", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL),
    FLD("STATUS_FOUR_WAY", "I",
        NJ_ACC_PUBLIC | NJ_ACC_STATIC | NJ_ACC_FINAL)
};

static const nj_builtin_method keylistener_methods[] = {
    M("keyChar",   "(CII)Z", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("keyDown",   "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("keyRepeat", "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("keyStatus", "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("keyUp",     "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

static const nj_builtin_method trackwheel_methods[] = {
    M("trackwheelClick",   "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("trackwheelRoll",    "(III)Z", NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT),
    M("trackwheelUnclick", "(II)Z",  NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

static const nj_builtin_method globalevent_methods[] = {
    M("eventOccurred", "(JIILjava/lang/Object;Ljava/lang/Object;)V",
      NJ_ACC_PUBLIC | NJ_ACC_ABSTRACT)
};

static const nj_builtin_field rim_app_fields[] = {
    FLD("_instance", "L" NJ_C_RIM_APP ";", NJ_ACC_STATIC)
};

static const nj_builtin_method rim_app_methods[] = {
    M("<init>", "()V", 0),
    M("getApplication", "()L" NJ_C_RIM_APP ";", NJ_ACC_PUBLIC | NJ_ACC_STATIC),
    M("addKeyListener", "(L" NJ_C_RIM_KEY ";)V", NJ_ACC_PUBLIC),
    M("addKeyListener", "(L" NJ_C_RIM_KEY ";Z)V", NJ_ACC_PUBLIC),
    M("removeKeyListener", "(L" NJ_C_RIM_KEY ";)V", NJ_ACC_PUBLIC),
    M("addTrackwheelListener", "(L" NJ_C_RIM_WHEEL ";)V", NJ_ACC_PUBLIC),
    M("removeTrackwheelListener", "(L" NJ_C_RIM_WHEEL ";)V", NJ_ACC_PUBLIC),
    M("addGlobalEventListener", "(L" NJ_C_RIM_GLOBAL ";)V", NJ_ACC_PUBLIC),
    M("removeGlobalEventListener", "(L" NJ_C_RIM_GLOBAL ";)V", NJ_ACC_PUBLIC),
    M("invokeLater", "(Ljava/lang/Runnable;)V", NJ_ACC_PUBLIC | NJ_ACC_FINAL),
    M("invokeLater", "(Ljava/lang/Runnable;JZ)I", NJ_ACC_PUBLIC | NJ_ACC_FINAL),
    M("invokeAndWait", "(Ljava/lang/Runnable;)V", NJ_ACC_PUBLIC | NJ_ACC_FINAL)
};

const nj_builtin_class nj_lib_rim_classes[] = {
    { NJ_C_RIM_KEYPAD, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      keypad_fields,
      (nj_u2)(sizeof(keypad_fields) / sizeof(keypad_fields[0])),
      NULL, 0u },
    { NJ_C_RIM_KEY, NJ_C_RIM_KEYPAD,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, keylistener_methods,
      (nj_u2)(sizeof(keylistener_methods) / sizeof(keylistener_methods[0])) },
    { NJ_C_RIM_WHEEL, NJ_C_RIM_KEYPAD,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, trackwheel_methods,
      (nj_u2)(sizeof(trackwheel_methods) / sizeof(trackwheel_methods[0])) },
    { NJ_C_RIM_GLOBAL, NULL,
      NJ_ACC_PUBLIC | NJ_ACC_INTERFACE | NJ_ACC_ABSTRACT,
      NULL, 0u, globalevent_methods,
      (nj_u2)(sizeof(globalevent_methods) / sizeof(globalevent_methods[0])) },
    { NJ_C_RIM_APP, "java/lang/Object", NJ_ACC_PUBLIC,
      rim_app_fields,
      (nj_u2)(sizeof(rim_app_fields) / sizeof(rim_app_fields[0])),
      rim_app_methods,
      (nj_u2)(sizeof(rim_app_methods) / sizeof(rim_app_methods[0])) }
};
const int nj_lib_rim_class_count =
    (int)(sizeof(nj_lib_rim_classes) / sizeof(nj_lib_rim_classes[0]));

const nj_native_entry nj_lib_rim_table[] = {
    { NJ_C_RIM_APP, "<init>", "()V", rim_app_init },
    { NJ_C_RIM_APP, "getApplication", "()L" NJ_C_RIM_APP ";", rim_app_get },
    { NJ_C_RIM_APP, "addKeyListener", "(L" NJ_C_RIM_KEY ";)V", rim_app_noop },
    { NJ_C_RIM_APP, "addKeyListener", "(L" NJ_C_RIM_KEY ";Z)V", rim_app_noop },
    { NJ_C_RIM_APP, "removeKeyListener", "(L" NJ_C_RIM_KEY ";)V", rim_app_noop },
    { NJ_C_RIM_APP, "addTrackwheelListener", "(L" NJ_C_RIM_WHEEL ";)V",
      rim_app_noop },
    { NJ_C_RIM_APP, "removeTrackwheelListener", "(L" NJ_C_RIM_WHEEL ";)V",
      rim_app_noop },
    { NJ_C_RIM_APP, "addGlobalEventListener", "(L" NJ_C_RIM_GLOBAL ";)V",
      rim_app_noop },
    { NJ_C_RIM_APP, "removeGlobalEventListener", "(L" NJ_C_RIM_GLOBAL ";)V",
      rim_app_noop },
    { NJ_C_RIM_APP, "invokeLater", "(Ljava/lang/Runnable;)V",
      rim_app_invoke_later },
    { NJ_C_RIM_APP, "invokeLater", "(Ljava/lang/Runnable;JZ)I",
      rim_app_invoke_later_timed },
    { NJ_C_RIM_APP, "invokeAndWait", "(Ljava/lang/Runnable;)V",
      rim_app_invoke_later }
};
const int nj_lib_rim_count =
    (int)(sizeof(nj_lib_rim_table) / sizeof(nj_lib_rim_table[0]));

static void rim_const_int(nj_vm *vm, const char *name, nj_s4 value)
{
    nj_field *f = nj_field_lookup(vm, NJ_C_RIM_KEYPAD, name, "I", 1);
    if (f) {
        nj_field_write_int(vm, NULL, f, value);
    }
}

nj_status nj_rim_late_init(nj_vm *vm)
{
    if (!vm) {
        return NJ_ERR;
    }
    rim_const_int(vm, "STATUS_ALT", 1);
    rim_const_int(vm, "STATUS_SHIFT", 2);
    rim_const_int(vm, "STATUS_CAPS_LOCK", 4);
    rim_const_int(vm, "STATUS_KEY_HELD_WHILE_ROLLING", 8);
    rim_const_int(vm, "STATUS_ALT_LOCK", 16);
    rim_const_int(vm, "STATUS_SHIFT_LEFT", 32);
    rim_const_int(vm, "STATUS_SHIFT_RIGHT", 64);
    rim_const_int(vm, "STATUS_NOT_FROM_KEYPAD", 32768);
    rim_const_int(vm, "STATUS_FOUR_WAY", 536870912);
    rim_const_int(vm, "STATUS_TRACKWHEEL", 1073741824);
    return NJ_OK;
}
