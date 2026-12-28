/*
 * javax.microedition.m2g (JSR-226): API/DOM/SVG smoke test.
 *
 * Pins the public class surface the corpus links against, the class
 * hierarchy that lets SVGImage stand in for ScalableImage, SVG traits,
 * SVGImage parsing, the animator/Canvas bridge and ScalableGraphics drawing
 * through a real LCDUI Image/Graphics pair.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <unistd.h>

#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"

#include "nj_internal.h"
#include "nj_midp.h"

static int g_pass;
static int g_fail;
static int g_resource_calls;
static char g_resource_uri[512];
static int g_event_calls;
static int g_remove_calls;
static int g_victim_calls;
static nj_ref g_remove_target;
static nj_ref g_remove_victim;

static nj_ref make_elem(nj_vm *vm, nj_ref doc, const char *qname);
static nj_status set_trait_str(nj_vm *vm, nj_ref el, const char *name,
                               const char *value);
static nj_ref new_svg_image(nj_vm *vm, const char *xml);
static nj_ref new_svg_image_handler(nj_vm *vm, const char *xml,
                                    nj_ref handler);
int nj_midp_image_size(nj_vm *vm, nj_ref image_obj, int *w, int *h);
nj_u4 *nj_midp_image_pixels(nj_vm *vm, nj_ref image_obj);
static int g_runner_calls;

static nj_status test_runner_run(nj_vm *vm, nj_thread *th,
                                 nj_value *args, nj_value *ret)
{
    (void)vm; (void)th; (void)args; (void)ret;
    g_runner_calls++;
    return NJ_OK;
}

static nj_status test_handler_request(nj_vm *vm, nj_thread *th,
                                      nj_value *args, nj_value *ret)
{
    (void)vm; (void)th; (void)ret;
    g_resource_calls++;
    if (args[1].r)
        nj_string_to_utf8(args[1].r, g_resource_uri,
                          (int)sizeof(g_resource_uri));
    else
        g_resource_uri[0] = 0;
    return NJ_OK;
}

static nj_status test_handler_completed(nj_vm *vm, nj_thread *th,
                                        nj_value *args, nj_value *ret)
{
    (void)vm; (void)th; (void)args; (void)ret;
    return NJ_OK;
}

static nj_status test_handler_event(nj_vm *vm, nj_thread *th,
                                    nj_value *args, nj_value *ret)
{
    (void)vm; (void)th; (void)args; (void)ret;
    g_event_calls++;
    return NJ_OK;
}

static nj_status test_remover_event(nj_vm *vm, nj_thread *th,
                                    nj_value *args, nj_value *ret)
{
    nj_value a[3];
    (void)th; (void)args; (void)ret;
    g_remove_calls++;
    if (!g_remove_target || !g_remove_victim) return NJ_OK;
    a[0].r = nj_string_new(vm, "click");
    a[1].r = g_remove_victim;
    a[2].i = 0;
    return nj_call(vm, g_remove_target, "org/w3c/dom/events/EventTarget",
                   "removeEventListener",
                   "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                   a, NULL);
}

static nj_status test_victim_event(nj_vm *vm, nj_thread *th,
                                   nj_value *args, nj_value *ret)
{
    (void)vm; (void)th; (void)args; (void)ret;
    g_victim_calls++;
    return NJ_OK;
}

#define OK(cond, msg)                                                          \
    do {                                                                       \
        if (cond) {                                                            \
            g_pass++;                                                          \
        } else {                                                               \
            g_fail++;                                                          \
            printf("FAIL %d: %s\n", __LINE__, (msg));                          \
        }                                                                      \
    } while (0)

#define D_SVGIMAGE "Ljavax/microedition/m2g/SVGImage;"
#define D_SIMAGE   "Ljavax/microedition/m2g/ScalableImage;"
#define D_SGRAPH   "Ljavax/microedition/m2g/ScalableGraphics;"
#define D_SVGANIM  "Ljavax/microedition/m2g/SVGAnimator;"
#define D_DOCUMENT "Lorg/w3c/dom/Document;"
#define D_ELEMENT  "Lorg/w3c/dom/Element;"
#define D_NODE     "Lorg/w3c/dom/Node;"
#define D_SVGELEM  "Lorg/w3c/dom/svg/SVGElement;"
#define D_SVGSVG   "Lorg/w3c/dom/svg/SVGSVGElement;"
#define D_SVGLOC   "Lorg/w3c/dom/svg/SVGLocatableElement;"
#define D_GRFX     "Ljavax/microedition/lcdui/Graphics;"
#define D_SVGPATH  "Lorg/w3c/dom/svg/SVGPath;"
#define D_SVGRAM  "Lorg/w3c/dom/svg/SVGRect;"
#define D_SVGMAT   "Lorg/w3c/dom/svg/SVGMatrix;"
#define D_SVGPOINT "Lorg/w3c/dom/svg/SVGPoint;"
#define D_SVGRGB   "Lorg/w3c/dom/svg/SVGRGBColor;"

static int has_exc(nj_vm *vm, const char *cls)
{
    int ok = vm->exception && vm->exception->cls &&
             strcmp(vm->exception->cls->name, cls) == 0;
    if (vm->exception) {
        printf("  exception: %s\n",
               vm->exception->cls ? vm->exception->cls->name : "?");
    }
    return ok;
}

static int is_exc_code(nj_vm *vm, const char *cls, int code)
{
    nj_field *f;
    if (!vm->exception || !vm->exception->cls ||
        strcmp(vm->exception->cls->name, cls) != 0)
        return 0;
    if (code < 0) return 1;
    f = nj_field_lookup(vm, cls, "code", "S", 0);
    return f && nj_field_read_int(vm, vm->exception, f) == code;
}

static void clear_exc(nj_vm *vm)
{
    if (vm->exception) nj_clear_exception(vm);
}

static nj_status call_ref(nj_vm *vm, nj_ref obj, const char *cls,
                          const char *name, const char *desc,
                          nj_value *args, nj_ref *out)
{
    nj_value r;
    nj_status st;
    r.r = NULL;
    st = nj_call(vm, obj, cls, name, desc, args, &r);
    if (out) {
        *out = r.r;
        if (st == NJ_OK && r.r) nj_root(vm, r.r);
    }
    return st;
}

static nj_status call_val(nj_vm *vm, nj_ref obj, const char *cls,
                         const char *name, const char *desc,
                         nj_value *args, nj_value *out)
{
    return nj_call(vm, obj, cls, name, desc, args, out);
}

static nj_status call_static_ref(nj_vm *vm, const char *cls, const char *name,
                                 const char *desc, nj_value *args,
                                 nj_ref *out)
{
    nj_value r;
    nj_status st;
    r.r = NULL;
    st = nj_call_static(vm, cls, name, desc, args, &r);
    if (out) {
        *out = r.r;
        if (st == NJ_OK && r.r) nj_root(vm, r.r);
    }
    return st;
}

static int str_is(nj_ref js, const char *s)
{
    return js && nj_string_equals_utf8(js, s);
}

static int fc_list_has(nj_vm *vm, nj_ref conn, const char *filter,
                       int include_hidden, const char *want)
{
    nj_value args[2], ret;
    nj_ref en = NULL;
    nj_u4 mark = nj_root_mark(vm);
    int found = 0;

    if (filter) {
        args[0].r = nj_root(vm, nj_string_new(vm, filter));
    } else {
        args[0].r = NULL;
    }
    args[1].i = include_hidden ? 1 : 0;
    ret.r = NULL;
    if ((filter
         ? nj_call(vm, conn, "javax/microedition/io/file/FileConnection",
                   "list", "(Ljava/lang/String;Z)Ljava/util/Enumeration;",
                   args, &ret)
         : nj_call(vm, conn, "javax/microedition/io/file/FileConnection",
                   "list", "()Ljava/util/Enumeration;", NULL, &ret)) != NJ_OK ||
        !ret.r) {
        nj_root_release(vm, mark);
        return 0;
    }
    en = nj_root(vm, ret.r);
    for (;;) {
        nj_value hm, next;
        if (nj_call(vm, en, "java/util/Enumeration", "hasMoreElements",
                    "()Z", NULL, &hm) != NJ_OK || !hm.i) {
            break;
        }
        next.r = NULL;
        if (nj_call(vm, en, "java/util/Enumeration", "nextElement",
                    "()Ljava/lang/Object;", NULL, &next) != NJ_OK ||
            !next.r) {
            break;
        }
        if (nj_string_equals_utf8(next.r, want)) {
            found = 1;
            break;
        }
    }
    nj_root_release(vm, mark);
    return found;
}

static void test_m2g_fc_policy(nj_vm *vm, nj_port *port)
{
    const char *root = "/tmp/nj2me_fc_policy";
    const char *visible = "/tmp/nj2me_fc_policy/visible.txt";
    const char *hidden = "/tmp/nj2me_fc_policy/.hidden";
    const char *spaced = "/tmp/nj2me_fc_policy/a b.txt";
    const char *truncfile = "/tmp/nj2me_fc_policy/trunc.txt";
    const char *sizedir = "/tmp/nj2me_fc_policy/sizedir";
    const char *sizenested = "/tmp/nj2me_fc_policy/sizedir/nested";
    const char *sizefile = "/tmp/nj2me_fc_policy/sizedir/a.txt";
    const char *sizehidden = "/tmp/nj2me_fc_policy/sizedir/.h";
    const char *sizenfile = "/tmp/nj2me_fc_policy/sizedir/nested/b.txt";
    const char *streamfile = "/tmp/nj2me_fc_policy/stream.txt";
    const char *streamren = "/tmp/nj2me_fc_policy/stream-renamed.txt";
    const char *deleteme = "/tmp/nj2me_fc_policy/deleteme.txt";
    const char *streamout = "/tmp/nj2me_fc_policy/streamout.txt";
    const char *old_fs = port ? port->fs_dir : NULL;
    char longname[136], longpath[192], longfilter[140];
    FILE *f;
    nj_value args[2];
    nj_ref conn = NULL, hconn = NULL;
    nj_status st;
    nj_u4 mark = nj_root_mark(vm);

    (void)mkdir(root, 0777);
    f = fopen(visible, "wb");
    if (f) { fputs("v", f); fclose(f); }
    f = fopen(hidden, "wb");
    if (f) { fputs("h", f); fclose(f); }
    f = fopen(spaced, "wb");
    if (f) { fputs("s", f); fclose(f); }
    f = fopen(truncfile, "wb");
    if (f) { fputs("ABCDEF", f); fclose(f); }
    memset(longname, 'a', 130);
    memcpy(longname + 130, ".txt", 5);
    snprintf(longpath, sizeof(longpath), "/tmp/nj2me_fc_policy/%s", longname);
    f = fopen(longpath, "wb");
    if (f) { fputs("l", f); fclose(f); }
    memset(longfilter, '?', 130);
    memcpy(longfilter + 130, ".txt", 5);
    (void)mkdir(sizedir, 0777);
    (void)mkdir(sizenested, 0777);
    f = fopen(sizefile, "wb");
    if (f) { fputs("abcd", f); fclose(f); }
    f = fopen(sizehidden, "wb");
    if (f) { fputs("xy", f); fclose(f); }
    f = fopen(sizenfile, "wb");
    if (f) { fputs("xyz", f); fclose(f); }
    f = fopen(streamfile, "wb");
    if (f) { fputs("abcdef", f); fclose(f); }
    f = fopen(deleteme, "wb");
    if (f) { fputs("ghij", f); fclose(f); }
    f = fopen(streamout, "wb");
    if (f) { fputs("klmn", f); fclose(f); }
    if (port) port->fs_dir = "/";

    args[0].r = nj_root(vm, nj_string_new(vm, "file:///root/tmp/nj2me_fc_policy"));
    args[1].i = 1;
    st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                         "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                         args, &conn);
    OK(st == NJ_OK && conn != NULL, "FC audit: opens the fixture directory");
    if (conn) {
        OK(fc_list_has(vm, conn, NULL, 0, "visible.txt"),
           "FC audit: list() includes a visible file");
        OK(!fc_list_has(vm, conn, NULL, 0, ".hidden"),
           "FC audit: list() excludes a dotfile");
        OK(fc_list_has(vm, conn, "*", 1, ".hidden"),
           "FC audit: list(\"*\", true) includes a dotfile");
        OK(fc_list_has(vm, conn, longfilter, 0, longname),
           "FC audit: list() filters names longer than 127 bytes");
        args[0].r = NULL;
        args[1].i = 0;
        st = nj_call(vm, conn, "javax/microedition/io/file/FileConnection",
                     "list", "(Ljava/lang/String;Z)Ljava/util/Enumeration;",
                     args, &args[0]);
        OK(st != NJ_OK && has_exc(vm, "java/lang/NullPointerException"),
           "FC audit: list(null, false) raises NullPointerException");
        clear_exc(vm);
        {
            const char *badfilters[] = { "bad/path", "bad\\path", "bad:path" };
            int bi;
            for (bi = 0; bi < 3; bi++) {
                args[0].r = nj_root(vm, nj_string_new(vm, badfilters[bi]));
                args[1].i = 0;
                st = nj_call(vm, conn,
                             "javax/microedition/io/file/FileConnection",
                             "list",
                             "(Ljava/lang/String;Z)Ljava/util/Enumeration;",
                             args, &args[0]);
                OK(st != NJ_OK &&
                   has_exc(vm, "java/lang/IllegalArgumentException"),
                   "FC audit: list rejects a filter with a path character");
                clear_exc(vm);
            }
        }
        {
            nj_ref path = NULL, name = NULL;
            st = call_ref(vm, conn,
                          "javax/microedition/io/file/FileConnection",
                          "getPath", "()Ljava/lang/String;", NULL, &path);
            OK(st == NJ_OK && str_is(path, "/root/tmp/"),
               "FC audit: getPath() keeps the root and drops the directory leaf");
            st = call_ref(vm, conn,
                          "javax/microedition/io/file/FileConnection",
                          "getName", "()Ljava/lang/String;", NULL, &name);
            OK(st == NJ_OK && str_is(name, "nj2me_fc_policy/"),
               "FC audit: getName() returns the directory name with a slash");
        }
    }

    {
        nj_ref rootconn = NULL, rpath = NULL, rname = NULL, fpath = NULL;
        args[0].r = nj_root(vm, nj_string_new(vm, "file:///root/"));
        args[1].i = 1;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &rootconn);
        OK(st == NJ_OK && rootconn != NULL, "FC audit: the root opens");
        if (rootconn) {
            st = call_ref(vm, rootconn,
                          "javax/microedition/io/file/FileConnection",
                          "getPath", "()Ljava/lang/String;", NULL, &rpath);
            OK(st == NJ_OK && str_is(rpath, "/root/"),
               "FC audit: the root getPath() is /root/");
            st = call_ref(vm, rootconn,
                          "javax/microedition/io/file/FileConnection",
                          "getName", "()Ljava/lang/String;", NULL, &rname);
            OK(st == NJ_OK && str_is(rname, ""),
               "FC audit: the root getName() is empty");
            (void)nj_call(vm, rootconn, "javax/microedition/io/Connection",
                          "close", "()V", NULL, NULL);
        }
        {
            nj_ref vf = NULL;
            args[0].r = nj_root(vm, nj_string_new(vm,
                                "file:///root/tmp/nj2me_fc_policy/visible.txt"));
            args[1].i = 1;
            st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                                 "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                                 args, &vf);
            if (vf) {
                st = call_ref(vm, vf,
                              "javax/microedition/io/file/FileConnection",
                              "getPath", "()Ljava/lang/String;", NULL, &fpath);
                OK(st == NJ_OK && str_is(fpath,
                   "/root/tmp/nj2me_fc_policy/"),
                   "FC audit: a file getPath() is its containing directory");
                (void)nj_call(vm, vf, "javax/microedition/io/Connection",
                              "close", "()V", NULL, NULL);
            }
        }
    }

    {
        nj_ref sconn = NULL, os = NULL;
        nj_value darg;
        nj_value dret;
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/sizedir/"));
        args[1].i = 1;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &sconn);
        OK(st == NJ_OK && sconn != NULL, "FC audit: sizedir opens");
        if (sconn) {
            darg.i = 0;
            dret.j = 0;
            st = nj_call(vm, sconn,
                         "javax/microedition/io/file/FileConnection",
                         "directorySize", "(Z)J", &darg, &dret);
            OK(st == NJ_OK && dret.j == 6,
               "FC audit: directorySize(false) sums direct files, including hidden");
            darg.i = 1;
            dret.j = 0;
            st = nj_call(vm, sconn,
                         "javax/microedition/io/file/FileConnection",
                         "directorySize", "(Z)J", &darg, &dret);
            OK(st == NJ_OK && dret.j == 9,
               "FC audit: directorySize(true) includes descendant files");
            (void)nj_call(vm, sconn, "javax/microedition/io/Connection",
                          "close", "()V", NULL, NULL);
        }
    }

    {
        nj_ref sf = NULL, s1 = NULL, s2 = NULL, s3 = NULL, so = NULL;
        nj_value ra[1];
        nj_value r;
        args[0].r = nj_root(vm, nj_string_new(vm, "file:///root/tmp/nj2me_fc_policy/stream.txt"));
        args[1].i = 3;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &sf);
        OK(st == NJ_OK && sf != NULL, "FC audit: stream fixture opens");
        if (sf) {
            st = call_ref(vm, sf,
                          "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &s1);
            OK(st == NJ_OK && s1 != NULL, "FC audit: stream opens before rename");
            ra[0].r = nj_root(vm, nj_string_new(vm, "stream-renamed.txt"));
            st = call_ref(vm, sf,
                          "javax/microedition/io/file/FileConnection",
                          "rename", "(Ljava/lang/String;)V", ra, NULL);
            OK(st == NJ_OK, "FC audit: rename succeeds with an open stream");
            r.i = 0;
            st = nj_call(vm, s1, "java/io/InputStream",
                         "read", "()I", NULL, &r);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: rename invalidates the old input stream");
            clear_exc(vm);
            (void)nj_call(vm, s1, "java/io/InputStream",
                          "close", "()V", NULL, NULL);
            st = call_ref(vm, sf,
                          "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &s2);
            OK(st == NJ_OK && s2 != NULL,
               "FC audit: a fresh stream opens after rename");
            (void)nj_call(vm, sf, "javax/microedition/io/Connection",
                          "close", "()V", NULL, NULL);
            r.i = 0;
            st = nj_call(vm, s2, "java/io/InputStream",
                         "read", "()I", NULL, &r);
            OK(st == NJ_OK && r.i == 'a',
               "FC audit: connection close leaves the open stream usable");
            (void)nj_call(vm, s2, "java/io/InputStream",
                          "close", "()V", NULL, NULL);
        }
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/deleteme.txt"));
        args[1].i = 3;
        sf = NULL;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &sf);
        if (sf) {
            (void)call_ref(vm, sf,
                           "javax/microedition/io/file/FileConnection",
                           "openInputStream", "()Ljava/io/InputStream;",
                           NULL, &s3);
            st = call_ref(vm, sf,
                          "javax/microedition/io/file/FileConnection",
                          "delete", "()V", NULL, NULL);
            OK(st == NJ_OK, "FC audit: delete succeeds with an open stream");
            r.i = 0;
            st = nj_call(vm, s3, "java/io/InputStream",
                         "read", "()I", NULL, &r);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: delete invalidates the old input stream");
            clear_exc(vm);
            (void)nj_call(vm, s3, "java/io/InputStream",
                          "close", "()V", NULL, NULL);
            (void)nj_call(vm, sf, "javax/microedition/io/Connection",
                          "close", "()V", NULL, NULL);
        }
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/streamout.txt"));
        args[1].i = 3;
        sf = NULL;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &sf);
        if (sf) {
            (void)call_ref(vm, sf,
                           "javax/microedition/io/file/FileConnection",
                           "openOutputStream", "()Ljava/io/OutputStream;",
                           NULL, &so);
            (void)nj_call(vm, sf, "javax/microedition/io/Connection",
                          "close", "()V", NULL, NULL);
            ra[0].i = 'Q';
            st = nj_call(vm, so, "java/io/OutputStream",
                         "write", "(I)V", ra, NULL);
            OK(st == NJ_OK,
               "FC audit: connection close leaves the old output stream usable");
            (void)nj_call(vm, so, "java/io/OutputStream",
                          "close", "()V", NULL, NULL);
        }
        {
            nj_ref modeconn = NULL;
            args[0].r = nj_root(vm, nj_string_new(vm,
                                "http://example.invalid/never-opened"));
            args[1].i = 0;
            st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                                 "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                                 args, &modeconn);
            OK(st != NJ_OK && modeconn == NULL &&
               has_exc(vm, "java/lang/IllegalArgumentException"),
               "FC audit: Connector.open rejects mode 0 for every scheme");
            clear_exc(vm);
            args[1].i = 99;
            st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                                 "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                                 args, &modeconn);
            OK(st != NJ_OK && modeconn == NULL &&
               has_exc(vm, "java/lang/IllegalArgumentException"),
               "FC audit: Connector.open rejects mode 99 for every scheme");
            clear_exc(vm);
        }
    }

    {
        nj_ref fconn = NULL, is1 = NULL, is2 = NULL, is3 = NULL, dis1 = NULL;
        nj_ref os1 = NULL, os2 = NULL, os3 = NULL;
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/visible.txt"));
        args[1].i = 3;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &fconn);
        OK(st == NJ_OK && fconn != NULL,
           "FC audit: opens file fixture for stream test");
        if (fconn) {
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &is1);
            OK(st == NJ_OK && is1 != NULL,
               "FC audit: first openInputStream succeeds");
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &is2);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: second openInputStream is rejected");
            clear_exc(vm);
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openDataInputStream", "()Ljava/io/DataInputStream;",
                          NULL, &dis1);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: openDataInputStream counts against the input slot");
            clear_exc(vm);
            if (is1) {
                (void)nj_call(vm, is1, "java/io/InputStream", "close",
                              "()V", NULL, NULL);
            }
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openDataInputStream", "()Ljava/io/DataInputStream;",
                          NULL, &dis1);
            OK(st == NJ_OK && dis1 != NULL,
               "FC audit: openDataInputStream succeeds after close");
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &is2);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: openInputStream is rejected while DataInputStream is open");
            clear_exc(vm);
            if (dis1) {
                (void)nj_call(vm, dis1, "java/io/DataInputStream", "close",
                              "()V", NULL, NULL);
            }
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openInputStream", "()Ljava/io/InputStream;",
                          NULL, &is3);
            OK(st == NJ_OK && is3 != NULL,
               "FC audit: openInputStream succeeds after close");
            if (is3) {
                (void)nj_call(vm, is3, "java/io/InputStream", "close",
                              "()V", NULL, NULL);
            }
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openOutputStream", "()Ljava/io/OutputStream;",
                          NULL, &os1);
            OK(st == NJ_OK && os1 != NULL,
               "FC audit: first openOutputStream succeeds");
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openOutputStream", "()Ljava/io/OutputStream;",
                          NULL, &os2);
            OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
               "FC audit: second openOutputStream is rejected");
            clear_exc(vm);
            if (os1) {
                (void)nj_call(vm, os1, "java/io/OutputStream", "close",
                              "()V", NULL, NULL);
            }
            st = call_ref(vm, fconn, "javax/microedition/io/file/FileConnection",
                          "openOutputStream", "()Ljava/io/OutputStream;",
                          NULL, &os3);
            OK(st == NJ_OK && os3 != NULL,
               "FC audit: openOutputStream succeeds after close");
            if (os3) {
                (void)nj_call(vm, os3, "java/io/OutputStream", "close",
                              "()V", NULL, NULL);
            }
            (void)nj_call(vm, fconn, "javax/microedition/io/Connection", "close",
                          "()V", NULL, NULL);
        }
    }

    args[0].r = nj_root(vm, nj_string_new(vm,
                                          "file:///root/tmp/nj2me_fc_policy/.hidden"));
    args[1].i = 1;
    st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                         "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                         args, &hconn);
    if (hconn) {
        nj_value r;
        r.i = 0;
        st = nj_call(vm, hconn, "javax/microedition/io/file/FileConnection",
                     "isHidden", "()Z", NULL, &r);
        OK(st == NJ_OK && r.i == 1,
           "FC audit: isHidden() is true for a dotfile");
    } else {
        OK(0, "FC audit: dotfile opens");
    }

    {
        nj_ref econn = NULL, got = NULL;
        nj_value r;
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/a%20b.txt"));
        args[1].i = 1;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &econn);
        OK(st == NJ_OK && econn != NULL,
           "FC audit: an escaped space resolves to the host filename");
        if (econn) {
            st = call_ref(vm, econn, "javax/microedition/io/file/FileConnection",
                          "getURL", "()Ljava/lang/String;", NULL, &got);
            OK(st == NJ_OK && str_is(got,
               "file:///root/tmp/nj2me_fc_policy/a%20b.txt"),
               "FC audit: getURL escapes a space");
            r.i = 0;
            st = nj_call(vm, econn, "javax/microedition/io/file/FileConnection",
                         "exists", "()Z", NULL, &r);
            OK(st == NJ_OK && r.i == 1,
               "FC audit: the escaped file URL exists");
        }
    }
    {
        nj_ref bad = NULL;
        args[0].r = nj_root(vm, nj_string_new(vm,
                            "file:///root/tmp/nj2me_fc_policy/a%00b.txt"));
        args[1].i = 1;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &bad);
        OK(st != NJ_OK && bad == NULL &&
           has_exc(vm, "javax/microedition/io/ConnectionNotFoundException"),
           "FC audit: an encoded NUL is refused");
        clear_exc(vm);
    }
    {
        nj_ref tconn = NULL, os = NULL;
        nj_value wa[1], oa[2];
        char got[32];
        size_t n;
        args[0].r = nj_root(vm, nj_string_new(vm,
                          "file:///root/tmp/nj2me_fc_policy/trunc.txt"));
        args[1].i = 3;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &tconn);
        OK(st == NJ_OK && tconn != NULL, "FC audit: opens truncate fixture");
        if (tconn) {
            st = call_ref(vm, tconn,
                          "javax/microedition/io/file/FileConnection",
                          "openOutputStream", "()Ljava/io/OutputStream;",
                          NULL, &os);
            OK(st == NJ_OK && os != NULL,
               "FC audit: openOutputStream succeeds");
            if (os) {
                wa[0].i = 'X';
                (void)nj_call(vm, os, "java/io/OutputStream", "write",
                              "(I)V", wa, NULL);
                wa[0].i = 'Y';
                (void)nj_call(vm, os, "java/io/OutputStream", "write",
                              "(I)V", wa, NULL);
                (void)call_ref(vm, os, "java/io/OutputStream", "close",
                               "()V", NULL, &os);
            }
            (void)call_ref(vm, tconn,
                           "javax/microedition/io/file/FileConnection",
                           "close", "()V", NULL, &os);
        }
        n = 0;
        f = fopen(truncfile, "rb");
        if (f) {
            n = fread(got, 1, sizeof(got) - 1, f);
            fclose(f);
        }
        got[n] = '\0';
        OK(strcmp(got, "XYCDEF") == 0,
           "FC audit: openOutputStream overwrites from the start without truncating");

        f = fopen(truncfile, "wb");
        if (f) { fputs("ABCDEF", f); fclose(f); }
        args[0].r = nj_root(vm, nj_string_new(vm,
                          "file:///root/tmp/nj2me_fc_policy/trunc.txt"));
        args[1].i = 3;
        tconn = NULL;
        os = NULL;
        st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                             "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                             args, &tconn);
        if (tconn) {
            oa[0].j = 2;
            oa[1].bits = 0;
            st = call_ref(vm, tconn,
                          "javax/microedition/io/file/FileConnection",
                          "openOutputStream", "(J)Ljava/io/OutputStream;",
                          oa, &os);
            OK(st == NJ_OK && os != NULL,
               "FC audit: openOutputStream(offset) succeeds");
            if (os) {
                wa[0].i = 'Z';
                (void)nj_call(vm, os, "java/io/OutputStream", "write",
                              "(I)V", wa, NULL);
                (void)call_ref(vm, os, "java/io/OutputStream", "close",
                               "()V", NULL, &os);
            }
            (void)call_ref(vm, tconn,
                           "javax/microedition/io/file/FileConnection",
                           "close", "()V", NULL, &os);
        }
        n = 0;
        f = fopen(truncfile, "rb");
        if (f) {
            n = fread(got, 1, sizeof(got) - 1, f);
            fclose(f);
        }
        got[n] = '\0';
        OK(strcmp(got, "ABZDEF") == 0,
           "FC audit: offset output stream does not truncate");
    }

    args[0].r = nj_root(vm, nj_string_new(vm, "file:///rootx.txt"));
    args[1].i = 1;
    st = nj_call_static(vm, "javax/microedition/io/Connector", "open",
                        "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                        args, &args[0]);
    OK(st != NJ_OK && has_exc(vm, "javax/microedition/io/ConnectionNotFoundException"),
       "FC audit: a file URL prefix cannot alias the root filesystem");
    clear_exc(vm);

    args[0].r = nj_root(vm, nj_string_new(vm,
                                          "file:///root/tmp/./nj2me_fc_policy"));
    args[1].i = 1;
    st = nj_call_static(vm, "javax/microedition/io/Connector", "open",
                        "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                        args, &args[0]);
    OK(st != NJ_OK && has_exc(vm, "javax/microedition/io/ConnectionNotFoundException"),
       "FC audit: a '.' path component is rejected");
    clear_exc(vm);

    {
        const char *delroot = "/tmp/nj2me_fc_root_del";
        struct stat sb;
        const char *root_urls[] = {
            "file:///root/",
            "file://localhost/root/"
        };
        int ri;

        (void)mkdir(delroot, 0777);
        if (port) port->fs_dir = delroot;
        for (ri = 0; ri < 2; ri++) {
            nj_ref rconn = NULL;

            args[0].r = nj_root(vm, nj_string_new(vm, root_urls[ri]));
            args[1].i = 3;
            st = call_static_ref(vm, "javax/microedition/io/Connector", "open",
                                 "(Ljava/lang/String;I)Ljavax/microedition/io/Connection;",
                                 args, &rconn);
            OK(st == NJ_OK && rconn != NULL,
               "FC root audit: opens a sandbox root URL");
            if (rconn) {
                st = call_ref(vm, rconn,
                              "javax/microedition/io/file/FileConnection",
                              "delete", "()V", NULL, NULL);
                OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
                   "FC root audit: delete() refuses the sandbox root");
                clear_exc(vm);
                OK(stat(delroot, &sb) == 0 && S_ISDIR(sb.st_mode),
                   "FC root audit: sandbox root survives a refused delete");
            }
        }
        if (port) port->fs_dir = "/";
        (void)rmdir(delroot);
    }

    if (port) port->fs_dir = old_fs;
    nj_root_release(vm, mark);
    (void)unlink(visible);
    (void)unlink(hidden);
    (void)unlink(spaced);
    (void)unlink(truncfile);
    (void)unlink(sizefile);
    (void)unlink(sizehidden);
    (void)unlink(sizenfile);
    (void)rmdir(sizenested);
    (void)rmdir(sizedir);
    (void)unlink(streamfile);
    (void)unlink(streamren);
    (void)unlink(deleteme);
    (void)unlink(streamout);
    (void)rmdir(root);
}

static nj_ref get_doc(nj_vm *vm, nj_ref img)
{
    nj_ref doc = NULL;
    nj_status st = call_ref(vm, img, "javax/microedition/m2g/SVGImage",
                            "getDocument", "()Lorg/w3c/dom/Document;",
                            NULL, &doc);
    return st == NJ_OK && doc ? nj_root(vm, doc) : NULL;
}

static nj_ref get_root(nj_vm *vm, nj_ref doc)
{
    nj_ref root = NULL;
    nj_status st = call_ref(vm, doc, "org/w3c/dom/Document",
                            "getDocumentElement", "()Lorg/w3c/dom/Element;",
                            NULL, &root);
    return st == NJ_OK && root ? nj_root(vm, root) : NULL;
}

static nj_ref doc_by_id(nj_vm *vm, nj_ref doc, const char *id)
{
    nj_value a[1], r;
    nj_status st;
    a[0].r = nj_string_new(vm, id);
    r.r = NULL;
    st = nj_call(vm, doc, "org/w3c/dom/Document", "getElementById",
                 "(Ljava/lang/String;)Lorg/w3c/dom/Element;", a, &r);
    return st == NJ_OK && r.r ? nj_root(vm, r.r) : NULL;
}

static void test_m2g_dom(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"32\" "
        "viewBox=\"0 0 24 32\">"
        "<g id=\"g1\"><rect id=\"r1\" x=\"1\" y=\"2\" width=\"10\" height=\"12\"/>"
        "<path id=\"p1\" d=\"M1 2 L5 6 L3 10\"/></g></svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref doc, root, r1, r1b, g1, p1, el, el2, tmp, other;
    nj_ref img2, doc2;
    nj_value a[6], ret;
    nj_status st;
    union { nj_u4 u; float f; } nanv;

    OK(img != NULL, "extended SVG parses");
    if (!img) return;
    doc = get_doc(vm, img);
    OK(doc != NULL, "getDocument returns a Document");
    root = get_root(vm, doc);
    OK(root != NULL, "getDocumentElement returns the svg root");
    if (!doc || !root) return;

    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/Node", "getLocalName",
                  "()Ljava/lang/String;", NULL, &ret.r);
    OK(st == NJ_OK && str_is(ret.r, "svg"), "root localName is svg");
    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/Node", "getNamespaceURI",
                  "()Ljava/lang/String;", NULL, &ret.r);
    OK(st == NJ_OK && str_is(ret.r, "http://www.w3.org/2000/svg"),
       "root namespace is SVG");
    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/Node", "getParentNode",
                  "()Lorg/w3c/dom/Node;", NULL, &ret.r);
    OK(st == NJ_OK && ret.r == doc, "root parent is the Document wrapper");

    r1 = doc_by_id(vm, doc, "r1");
    r1b = doc_by_id(vm, doc, "r1");
    OK(r1 != NULL && r1 == r1b, "getElementById caches and finds r1");
    g1 = doc_by_id(vm, doc, "g1");
    p1 = doc_by_id(vm, doc, "p1");
    OK(g1 != NULL && p1 != NULL, "getElementById finds g1/p1");
    if (!r1 || !g1 || !p1) return;

    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGElement",
                  "getFirstElementChild", "()Lorg/w3c/dom/Element;",
                  NULL, &ret.r);
    OK(st == NJ_OK && ret.r == g1, "svg firstElementChild is g1");
    ret.r = NULL;
    st = call_ref(vm, g1, "org/w3c/dom/svg/SVGElement",
                  "getFirstElementChild", "()Lorg/w3c/dom/Element;",
                  NULL, &ret.r);
    OK(st == NJ_OK && ret.r == r1, "g1 firstElementChild is r1");
    ret.r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement",
                  "getNextElementSibling", "()Lorg/w3c/dom/Element;",
                  NULL, &ret.r);
    OK(st == NJ_OK && ret.r == p1, "r1 nextElementSibling is p1");
    ret.r = NULL;
    st = call_ref(vm, p1, "org/w3c/dom/svg/SVGElement",
                  "getNextElementSibling", "()Lorg/w3c/dom/Element;",
                  NULL, &ret.r);
    OK(st == NJ_OK && ret.r == NULL, "p1 has no next sibling");

    /* Bounding boxes: geometry and path, plus screen-space identity map. */
    ret.r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGLocatableElement", "getBBox",
                  "()" D_SVGRAM, NULL, &ret.r);
    el = ret.r;
    OK(st == NJ_OK && el != NULL, "rect.getBBox returns SVGRect");
    if (el) {
        ret.f = 0.0f;
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getX", "()F", NULL, &ret);
        OK(ret.f == 1.0f, "rect bbox x=1");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getY", "()F", NULL, &ret);
        OK(ret.f == 2.0f, "rect bbox y=2");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getWidth", "()F", NULL, &ret);
        OK(ret.f == 10.0f, "rect bbox width=10");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getHeight", "()F", NULL, &ret);
        OK(ret.f == 12.0f, "rect bbox height=12");
    }
    ret.r = NULL;
    st = call_ref(vm, p1, "org/w3c/dom/svg/SVGLocatableElement", "getBBox",
                  "()" D_SVGRAM, NULL, &ret.r);
    el = ret.r;
    OK(st == NJ_OK && el != NULL, "path.getBBox returns SVGRect");
    if (el) {
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getX", "()F", NULL, &ret);
        OK(ret.f == 1.0f, "path bbox x=1");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getY", "()F", NULL, &ret);
        OK(ret.f == 2.0f, "path bbox y=2");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getWidth", "()F", NULL, &ret);
        OK(ret.f == 4.0f, "path bbox width=4");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getHeight", "()F", NULL, &ret);
        OK(ret.f == 8.0f, "path bbox height=8");
    }
    ret.r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGLocatableElement", "getScreenBBox",
                  "()" D_SVGRAM, NULL, &ret.r);
    el = ret.r;
    OK(st == NJ_OK && el != NULL, "rect.getScreenBBox works");
    if (el) {
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getX", "()F", NULL, &ret);
        OK(ret.f == 1.0f, "screen bbox x=1");
        call_val(vm, el, "org/w3c/dom/svg/SVGRect", "getWidth", "()F", NULL, &ret);
        OK(ret.f == 10.0f, "screen bbox width=10");
    }
    ret.r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGLocatableElement", "getScreenCTM",
                  "()" D_SVGMAT, NULL, &ret.r);
    tmp = ret.r;
    OK(st == NJ_OK && tmp != NULL, "getScreenCTM returns matrix");
    if (tmp) {
        a[0].i = 0;
        call_val(vm, tmp, "org/w3c/dom/svg/SVGMatrix", "getComponent", "(I)F",
                 a, &ret);
        OK(ret.f == 1.0f, "screen CTM a=1");
        a[0].i = 4;
        call_val(vm, tmp, "org/w3c/dom/svg/SVGMatrix", "getComponent", "(I)F",
                 a, &ret);
        OK(ret.f == 0.0f, "screen CTM e=0");
    }

    /* Trait type detection, validation and value round trips. */
    ret.r = NULL;
    a[0].r = nj_string_new(vm, "stroke");
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "getRGBColorTrait",
                  "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRGBColor;",
                  a, &ret.r);
    OK(st == NJ_OK && ret.r == NULL, "unset stroke color trait returns null");
    ret.r = NULL;
    a[0].r = nj_string_new(vm, "fill-rule");
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "getTrait",
                  "(Ljava/lang/String;)Ljava/lang/String;", a, &ret.r);
    OK(st == NJ_OK && str_is(ret.r, "nonzero"),
       "default fill-rule trait is nonzero");
    st = set_trait_str(vm, r1, "fill-rule", NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException",
                                 15), "setTrait rejects null value");
    clear_exc(vm);
    clear_exc(vm);
    st = set_trait_str(vm, r1, NULL, "1");
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "setTrait rejects null name");
    clear_exc(vm);
    a[0].r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "getTrait",
                  "(Ljava/lang/String;)Ljava/lang/String;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "getTrait rejects null name");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "urn:test");
    a[1].r = nj_string_new(vm, "x");
    a[2].r = nj_string_new(vm, "5");
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setTraitNS",
                  "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
                  a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "setTraitNS rejects non-empty namespace");
    clear_exc(vm);
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                  "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "getTraitNS rejects non-empty namespace");
    clear_exc(vm);

    a[0].r = nj_string_new(vm, "x");
    a[1].f = 12.5f;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setFloatTrait",
                  "(Ljava/lang/String;F)V", a, NULL);
    OK(st == NJ_OK, "setFloatTrait works");
    ret.f = 0.0f;
    st = call_val(vm, r1, "org/w3c/dom/svg/SVGElement", "getFloatTrait",
                  "(Ljava/lang/String;)F", a, &ret);
    OK(st == NJ_OK && ret.f == 12.5f, "getFloatTrait returns 12.5");
    nanv.u = 0x7fc00000u;
    a[1].f = nanv.f;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setFloatTrait",
                  "(Ljava/lang/String;F)V", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
       "setFloatTrait rejects NaN");
    clear_exc(vm);

    a[0].r = nj_string_new(vm, "transform");
    a[1].r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setMatrixTrait",
                  "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGMatrix;)V", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
       "setMatrixTrait rejects null matrix");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "d");
    a[1].r = NULL;
    st = call_ref(vm, p1, "org/w3c/dom/svg/SVGElement", "setPathTrait",
                  "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
       "setPathTrait rejects null path");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "fill");
    a[1].r = NULL;
    st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setRGBColorTrait",
                  "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRGBColor;)V",
                  a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
       "setRGBColorTrait rejects null color");
    clear_exc(vm);

    /* IMG/SVG SVG DOM factories and geometry objects. */
    ret.r = NULL;
    a[0].f = 1.0f; a[1].f = 0.0f; a[2].f = 0.0f;
    a[3].f = 1.0f; a[4].f = 2.0f; a[5].f = 3.0f;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "createSVGMatrixComponents", "(FFFFFF)" D_SVGMAT, a, &ret.r);
    el = ret.r;
    OK(st == NJ_OK && el != NULL, "createSVGMatrixComponents works");
    if (el) {
        a[0].i = 4;
        ret.f = 0.0f;
        call_val(vm, el, "org/w3c/dom/svg/SVGMatrix", "getComponent", "(I)F",
                 a, &ret);
        OK(ret.f == 2.0f, "matrix component 4 is 2");
        ret.r = NULL;
        call_ref(vm, el, "org/w3c/dom/svg/SVGMatrix", "inverse",
                 "()Lorg/w3c/dom/svg/SVGMatrix;", NULL, &ret.r);
        OK(ret.r != NULL, "matrix.inverse returns a matrix");
        if (ret.r) {
            a[0].i = 4;
            call_val(vm, ret.r, "org/w3c/dom/svg/SVGMatrix", "getComponent",
                     "(I)F", a, &ret);
            OK(ret.f == -2.0f, "inverse translation is -2");
        }
    }
    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "createSVGRect", "()" D_SVGRAM, NULL, &ret.r);
    tmp = ret.r;
    OK(st == NJ_OK && tmp != NULL, "createSVGRect works");
    if (tmp) {
        a[0].f = 20.0f;
        call_ref(vm, tmp, "org/w3c/dom/svg/SVGRect", "setWidth", "(F)V", a, NULL);
        call_ref(vm, tmp, "org/w3c/dom/svg/SVGRect", "setHeight", "(F)V", a, NULL);
        a[0].r = nj_string_new(vm, "viewBox");
        a[1].r = tmp;
        st = call_ref(vm, root, "org/w3c/dom/svg/SVGElement", "setRectTrait",
                      "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRect;)V",
                      a, NULL);
        OK(st == NJ_OK, "setRectTrait accepts valid rect");
        a[0].f = -1.0f;
        call_ref(vm, tmp, "org/w3c/dom/svg/SVGRect", "setWidth", "(F)V",
                 a, NULL);
        a[0].r = nj_string_new(vm, "viewBox");
        a[1].r = tmp;
        st = call_ref(vm, root, "org/w3c/dom/svg/SVGElement", "setRectTrait",
                      "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRect;)V",
                      a, NULL);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "setRectTrait rejects negative width");
        clear_exc(vm);
    }

    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "createSVGPath", "()" D_SVGPATH, NULL, &ret.r);
    tmp = ret.r;
    OK(st == NJ_OK && tmp != NULL, "createSVGPath works");
    if (tmp) {
        a[0].f = 1.0f;
        a[1].f = 2.0f;
        st = call_ref(vm, tmp, "org/w3c/dom/svg/SVGPath", "lineTo",
                      "(FF)V", a, NULL);
        OK(st == NJ_OK, "path.lineTo executes");
        a[0].r = nj_string_new(vm, "d");
        a[1].r = tmp;
        st = call_ref(vm, p1, "org/w3c/dom/svg/SVGElement", "setPathTrait",
                      "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V",
                      a, NULL);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "setPathTrait rejects path not beginning with MOVE_TO");
        clear_exc(vm);
        ret.r = NULL;
        call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                 "createSVGPath", "()" D_SVGPATH, NULL, &ret.r);
        tmp = ret.r;
        if (tmp) {
            a[0].f = 1.0f; a[1].f = 2.0f;
            call_ref(vm, tmp, "org/w3c/dom/svg/SVGPath", "moveTo",
                     "(FF)V", a, NULL);
            a[0].f = 5.0f; a[1].f = 6.0f;
            call_ref(vm, tmp, "org/w3c/dom/svg/SVGPath", "lineTo",
                     "(FF)V", a, NULL);
            a[0].f = 7.0f; a[1].f = 8.0f; a[2].f = 9.0f; a[3].f = 10.0f;
            call_ref(vm, tmp, "org/w3c/dom/svg/SVGPath", "quadTo",
                     "(FFFF)V", a, NULL);
            call_ref(vm, tmp, "org/w3c/dom/svg/SVGPath", "close",
                     "()V", NULL, NULL);
            ret.i = -1;
            call_val(vm, tmp, "org/w3c/dom/svg/SVGPath",
                     "getNumberOfSegments", "()I", NULL, &ret);
            OK(ret.i == 4, "path has 4 segments");
            a[0].i = 0;
            ret.i = -1;
            call_val(vm, tmp, "org/w3c/dom/svg/SVGPath", "getSegment",
                     "(I)S", a, &ret);
            OK(ret.i == 77, "first path segment is MOVE_TO");
            a[0].i = 3;
            ret.i = -1;
            call_val(vm, tmp, "org/w3c/dom/svg/SVGPath", "getSegment",
                     "(I)S", a, &ret);
            OK(ret.i == 90, "last path segment is CLOSE");
            a[0].i = 2; a[1].i = 3;
            ret.f = 0.0f;
            call_val(vm, tmp, "org/w3c/dom/svg/SVGPath", "getSegmentParam",
                     "(II)F", a, &ret);
            OK(ret.f == 10.0f, "quadTo final y=10");
            a[0].i = 0; a[1].i = 2;
            st = call_val(vm, tmp, "org/w3c/dom/svg/SVGPath", "getSegmentParam",
                          "(II)F", a, &ret);
            OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 1),
               "getSegmentParam rejects out-of-range param");
            clear_exc(vm);
            a[0].r = nj_string_new(vm, "d");
            a[1].r = tmp;
            st = call_ref(vm, p1, "org/w3c/dom/svg/SVGElement", "setPathTrait",
                          "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGPath;)V",
                          a, NULL);
            OK(st == NJ_OK, "setPathTrait accepts valid path");
            ret.r = NULL;
            a[0].r = nj_string_new(vm, "d");
            st = call_ref(vm, p1, "org/w3c/dom/svg/SVGElement", "getPathTrait",
                          "(Ljava/lang/String;)" D_SVGPATH, a, &ret.r);
            OK(st == NJ_OK && ret.r != NULL, "getPathTrait round-trips");
            if (ret.r) {
                nj_ref path_rt = ret.r;
                st = call_val(vm, path_rt, "org/w3c/dom/svg/SVGPath",
                         "getNumberOfSegments", "()I", NULL, &ret);
                OK(ret.i == 4, "round-tripped path has 4 segments");
            }
        }
    }

    ret.r = NULL;
    a[0].i = 10; a[1].i = 20; a[2].i = 30; a[3].r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "createSVGRGBColor", "(III)" D_SVGRGB, a, &ret.r);
    tmp = ret.r;
    OK(st == NJ_OK && tmp != NULL, "createSVGRGBColor works");
    if (tmp) {
        ret.i = -1;
        call_val(vm, tmp, "org/w3c/dom/svg/SVGRGBColor", "getGreen", "()I",
                 NULL, &ret);
        OK(ret.i == 20, "RGB green is 20");
        a[0].r = nj_string_new(vm, "fill");
        a[1].r = tmp;
        st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement", "setRGBColorTrait",
                      "(Ljava/lang/String;Lorg/w3c/dom/svg/SVGRGBColor;)V",
                      a, NULL);
        OK(st == NJ_OK, "setRGBColorTrait accepts color");
        ret.r = NULL;
        a[0].r = nj_string_new(vm, "fill");
        st = call_ref(vm, r1, "org/w3c/dom/svg/SVGElement",
                      "getRGBColorTrait", "(Ljava/lang/String;)" D_SVGRGB,
                      a, &ret.r);
        OK(st == NJ_OK && ret.r != NULL, "getRGBColorTrait returns color");
        if (ret.r) {
            nj_ref col_rt = ret.r;
            st = call_val(vm, col_rt, "org/w3c/dom/svg/SVGRGBColor", "getBlue", "()I",
                     NULL, &ret);
            OK(st == NJ_OK && ret.i == 30, "color trait blue is 30");
        }
    }
    a[0].i = 256; a[1].i = 0; a[2].i = 0;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "createSVGRGBColor", "(III)" D_SVGRGB, a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/svg/SVGException", 1),
       "createSVGRGBColor rejects 256");
    clear_exc(vm);

    /* SVGSVGElement scale/translate live state. */
    ret.f = 0.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "getCurrentScale",
             "()F", NULL, &ret);
    OK(ret.f == 1.0f, "default currentScale is 1");
    a[0].f = 0.0f;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "setCurrentScale", "(F)V", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
       "setCurrentScale(0) raises INVALID_ACCESS_ERR");
    clear_exc(vm);
    a[0].f = 2.0f;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "setCurrentScale", "(F)V", a, NULL);
    OK(st == NJ_OK, "setCurrentScale(2) works");
    ret.r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                  "getCurrentTranslate", "()" D_SVGPOINT, NULL, &ret.r);
    OK(st == NJ_OK && ret.r != NULL, "getCurrentTranslate returns point");
    el = ret.r;
    if (el) {
        a[0].f = 5.0f;
        call_ref(vm, el, "org/w3c/dom/svg/SVGPoint", "setX", "(F)V", a, NULL);
        ret.f = 0.0f;
        call_val(vm, el, "org/w3c/dom/svg/SVGPoint", "getX", "()F", NULL, &ret);
        OK(ret.f == 5.0f, "currentTranslate x=5");
        ret.r = NULL;
        call_ref(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                 "getCurrentTranslate", "()" D_SVGPOINT, NULL, &ret.r);
        OK(ret.r != NULL, "second getCurrentTranslate works");
        if (ret.r) {
            call_val(vm, ret.r, "org/w3c/dom/svg/SVGPoint", "getX", "()F",
                     NULL, &ret);
            OK(ret.f == 5.0f, "live translate reflects setX");
        }
    }

    /* Node tree mutation rules and DOMException codes. */
    a[0].r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "java/lang/NullPointerException", -1),
       "appendChild(null) raises NullPointerException");
    clear_exc(vm);
    a[0].r = NULL; a[1].r = NULL;
    st = call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                  "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "java/lang/NullPointerException", -1),
       "createElementNS(null, null) raises NPE");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
    st = call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                  "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "java/lang/NullPointerException", -1),
       "createElementNS(valid, null) raises NPE");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "urn:not-svg");
    a[1].r = nj_string_new(vm, "rect");
    st = call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                  "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "createElementNS rejects foreign namespace");
    clear_exc(vm);
    a[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
    a[1].r = nj_string_new(vm, "script");
    st = call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                  "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "createElementNS rejects unsupported tag");
    clear_exc(vm);
    {
        static const char *const tags[] = {
            "rect", "circle", "ellipse", "line", "path", "use", "image",
            "text", "a", "g"
        };
        unsigned i;
        for (i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) {
            el = make_elem(vm, doc, tags[i]);
            OK(el != NULL, "createElementNS supports required tag");
        }
        a[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
        a[1].r = nj_string_new(vm, "polygon");
        ret.r = NULL;
        st = call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                      "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                      a, &ret.r);
        OK(st == NJ_OK && ret.r != NULL,
           "createElementNS supports polygon");
    }
    a[0].r = nj_string_new(vm, "g1");
    st = call_ref(vm, doc, "org/w3c/dom/Document", "getElementById",
                  "(Ljava/lang/String;)Lorg/w3c/dom/Element;", a, &ret.r);
    OK(st == NJ_OK && ret.r == g1, "getElementById finds g1 wrapper");
    a[0].r = NULL;
    st = call_ref(vm, doc, "org/w3c/dom/Document", "getElementById",
                  "(Ljava/lang/String;)Lorg/w3c/dom/Element;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "java/lang/NullPointerException", -1),
       "getElementById(null) raises NPE");
    clear_exc(vm);

    el = make_elem(vm, doc, "g");
    OK(el != NULL, "created g element");
    if (el) {
        a[0].r = nj_string_new(vm, "g2");
        call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "setId",
                 "(Ljava/lang/String;)V", a, NULL);
        a[0].r = el;
        st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                      "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
        OK(st == NJ_OK && ret.r == el, "appendChild(g2) works");
        tmp = doc_by_id(vm, doc, "g2");
        OK(tmp == el, "getElementById finds appended g2");
        el2 = make_elem(vm, doc, "g");
        a[0].r = nj_string_new(vm, "g2");
        st = call_ref(vm, el2, "org/w3c/dom/svg/SVGElement", "setId",
                 "(Ljava/lang/String;)V", a, NULL);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "setId rejects duplicate element id");
        clear_exc(vm);
        a[0].r = el;
        st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                      "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "appendChild rejects moving an element with an id");
        clear_exc(vm);
        a[0].r = el;
        st = call_ref(vm, root, "org/w3c/dom/Node", "removeChild",
                      "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "removeChild rejects element with id");
        clear_exc(vm);
        a[0].r = el;
        st = call_ref(vm, el, "org/w3c/dom/Node", "appendChild",
                      "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 3),
           "appendChild(self) raises HIERARCHY_REQUEST_ERR");
        clear_exc(vm);
    }
    {
        nj_ref g1a = doc_by_id(vm, doc, "g1");
        a[0].r = g1a;
        st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                      "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
        OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 15),
           "appendChild rejects moving g1 with id");
        clear_exc(vm);
    }
    el = make_elem(vm, doc, "path");
    a[0].r = el;
    st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st == NJ_OK, "appendChild(no-id path) works");
    a[0].r = el;
    st = call_ref(vm, root, "org/w3c/dom/Node", "removeChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st == NJ_OK, "removeChild(no-id path) works");
    st = call_ref(vm, root, "org/w3c/dom/Node", "removeChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 8),
       "removeChild twice raises NOT_FOUND_ERR");
    clear_exc(vm);
    el = make_elem(vm, doc, "path");
    a[0].r = el; a[1].r = NULL;
    st = call_ref(vm, root, "org/w3c/dom/Node", "insertBefore",
                  "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;",
                  a, &ret.r);
    OK(st == NJ_OK && ret.r == el, "insertBefore(child, null) appends");
    a[0].r = make_elem(vm, doc, "circle");
    a[1].r = r1; /* not a direct child of root */
    st = call_ref(vm, root, "org/w3c/dom/Node", "insertBefore",
                  "(Lorg/w3c/dom/Node;Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;",
                  a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 8),
       "insertBefore rejects non-child reference");
    clear_exc(vm);
    a[0].r = el;
    st = call_ref(vm, root, "org/w3c/dom/Node", "removeChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st == NJ_OK, "cleanup inserted path");
    a[0].r = root;
    st = call_ref(vm, doc, "org/w3c/dom/Node", "removeChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "Document.removeChild root raises NOT_SUPPORTED_ERR");
    clear_exc(vm);

    img2 = new_svg_image(vm, xml);
    doc2 = img2 ? get_doc(vm, img2) : NULL;
    other = doc2 ? make_elem(vm, doc2, "rect") : NULL;
    a[0].r = other;
    st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(other && st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 4),
       "appendChild rejects element from another document");
    clear_exc(vm);
    el = make_elem(vm, doc, "path");
    a[0].r = el;
    st = call_ref(vm, doc, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, &ret.r);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 3),
       "Document rejects a second document element");
    clear_exc(vm);

    /* font-weight returns computed numeric values, including inheritance. */
    {
        const char *wxml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"20\">"
            "<g id=\"wg\" font-weight=\"bold\">"
            "<text id=\"w1\" font-weight=\"lighter\">W</text>"
            "<text id=\"w2\" font-weight=\"bolder\">W</text>"
            "<text id=\"w3\">W</text></g>"
            "<text id=\"w4\" style=\"font-weight:900\">W</text>"
            "<text id=\"w5\">W</text></svg>";
        static const struct { const char *id; const char *want; } cases[] = {
            { "w1", "400" }, { "w2", "900" }, { "w3", "700" },
            { "w4", "900" }, { "w5", "400" }
        };
        nj_ref wi = new_svg_image(vm, wxml);
        nj_ref wd = wi ? get_doc(vm, wi) : NULL;
        unsigned i;
        OK(wi != NULL && wd != NULL, "font-weight fixture parses");
        if (wi && wd) {
            for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
                nj_ref we = doc_by_id(vm, wd, cases[i].id);
                ret.r = NULL;
                a[0].r = nj_string_new(vm, "font-weight");
                if (we)
                    call_ref(vm, we, "org/w3c/dom/svg/SVGElement", "getTrait",
                             "(Ljava/lang/String;)Ljava/lang/String;",
                             a, &ret.r);
                OK(we && str_is(ret.r, cases[i].want),
                   "computed font-weight trait is numeric");
            }
        }
    }
}

static nj_ref make_elem(nj_vm *vm, nj_ref doc, const char *qname)
{
    nj_value a[2], r;
    nj_status st;
    a[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
    a[1].r = nj_string_new(vm, qname);
    r.r = NULL;
    st = nj_call(vm, doc, "org/w3c/dom/Document", "createElementNS",
                 "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                 a, &r);
    return st == NJ_OK && r.r ? nj_root(vm, r.r) : NULL;
}

static nj_status set_trait_str(nj_vm *vm, nj_ref el, const char *name,
                               const char *value)
{
    nj_value a[2];
    a[0].r = name ? nj_string_new(vm, name) : NULL;
    a[1].r = value ? nj_string_new(vm, value) : NULL;
    return nj_call(vm, el, "org/w3c/dom/svg/SVGElement", "setTrait",
                   "(Ljava/lang/String;Ljava/lang/String;)V", a, NULL);
}

static void test_m2g_dom_audit(nj_vm *vm)
{
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img, doc, root, r1, g1, child, use, use2, bad;
    nj_value a[3], ret;
    nj_status st;

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<g id=\"g1\"><rect id=\"r1\" x=\"0\" y=\"0\" width=\"5\" height=\"5\"/>"
        "</g></svg>");
    OK(img != NULL, "DOM audit fixture parses");
    if (!img) { nj_root_release(vm, mark); return; }
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    r1 = doc_by_id(vm, doc, "r1");
    g1 = doc_by_id(vm, doc, "g1");
    OK(doc && root && r1 && g1, "DOM audit fixture nodes found");
    if (!doc || !root || !r1 || !g1) { nj_root_release(vm, mark); return; }

    a[0].r = root;
    st = call_ref(vm, doc, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 3),
       "Document.appendChild rejects element child");
    clear_exc(vm);

    child = make_elem(vm, doc, "rect");
    OK(child != NULL, "create rect child");
    a[0].r = child;
    st = call_ref(vm, r1, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 3),
       "rect rejects nested rect child");
    clear_exc(vm);

    bad = make_elem(vm, doc, "bogus");
    OK(bad == NULL && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
       "createElementNS rejects unsupported element");
    clear_exc(vm);

    use = make_elem(vm, doc, "use");
    a[0].r = nj_string_new(vm, "http://www.w3.org/1999/xlink");
    a[1].r = nj_string_new(vm, "href");
    a[2].r = nj_string_new(vm, "#missing");
    st = call_ref(vm, use, "org/w3c/dom/svg/SVGElement", "setTraitNS",
                  "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
                  a, NULL);
    OK(st == NJ_OK, "setTraitNS works on detached use");
    a[0].r = use;
    st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
    OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 11),
       "append rejects use with invalid href");
    clear_exc(vm);

    use2 = make_elem(vm, doc, "use");
    a[0].r = nj_string_new(vm, "http://www.w3.org/1999/xlink");
    a[1].r = nj_string_new(vm, "href");
    a[2].r = nj_string_new(vm, "#g1");
    st = call_ref(vm, use2, "org/w3c/dom/svg/SVGElement", "setTraitNS",
                  "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V",
                  a, NULL);
    OK(st == NJ_OK, "setTraitNS valid href on detached use");
    a[0].r = use2;
    st = call_ref(vm, root, "org/w3c/dom/Node", "appendChild",
                  "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
    OK(st == NJ_OK && !nj_has_exception(vm),
       "append accepts use with valid href");
    clear_exc(vm);

    bad = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><bogus/></svg>");
    OK(bad == NULL && has_exc(vm, "java/io/IOException"),
       "parser rejects unsupported element");
    clear_exc(vm);
    nj_root_release(vm, mark);
}

static nj_ref new_svg_image_handler(nj_vm *vm, const char *xml,
                                    nj_ref handler)
{
    nj_ref bais, bytes, img = NULL;
    nj_class *bc;
    nj_u4 mark;
    nj_value args[2];
    nj_status st;

    bc = nj_class_lookup(vm, "java/io/ByteArrayInputStream");
    if (!bc) return NULL;
    bytes = nj_byte_array_new(vm, (nj_u4)strlen(xml));
    if (!bytes) return NULL;
    memcpy(nj_array_data(bytes), xml, strlen(xml));
    bais = nj_object_new(vm, "java/io/ByteArrayInputStream");
    if (!bais) return NULL;
    mark = nj_root_mark(vm);
    bais = nj_root(vm, bais);
    args[0].r = bytes;
    st = nj_call_special(vm, bais, "java/io/ByteArrayInputStream", "<init>",
                         "([B)V", args, NULL);
    if (st != NJ_OK) { nj_root_release(vm, mark); return NULL; }
    args[0].r = bais;
    args[1].r = NULL;
    args[1].r = handler;
    {
        nj_value ret;
        ret.r = NULL;
        st = nj_call_static(vm, "javax/microedition/m2g/SVGImage", "createImage",
                            "(Ljava/io/InputStream;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
                            args, &ret);
        img = ret.r;
    }
    nj_root_release(vm, mark);
    if (st == NJ_OK && img) nj_root(vm, img);
    return st == NJ_OK ? img : NULL;
}

static nj_ref new_svg_image(nj_vm *vm, const char *xml)
{
    return new_svg_image_handler(vm, xml, NULL);
}


static float geom_f(nj_vm *vm, nj_ref o, const char *cls, const char *name)
{
    nj_value r;
    r.f = -99999.0f;
    if (call_val(vm, o, cls, name, "()F", NULL, &r) != NJ_OK ||
        nj_has_exception(vm))
        return -99999.0f;
    return r.f;
}

static nj_ref geom_rect(nj_vm *vm, nj_ref o, const char *cls,
                        const char *name)
{
    nj_value args[0];
    nj_ref r = NULL;
    if (call_ref(vm, o, cls, name, "()Lorg/w3c/dom/svg/SVGRect;",
                 args, &r) != NJ_OK || nj_has_exception(vm) || !r)
        return NULL;
    return r;
}

static nj_ref geom_ctm(nj_vm *vm, nj_ref o)
{
    nj_ref r = NULL;
    if (call_ref(vm, o, "org/w3c/dom/svg/SVGLocatableElement",
                 "getScreenCTM", "()Lorg/w3c/dom/svg/SVGMatrix;",
                 NULL, &r) != NJ_OK || nj_has_exception(vm))
        return NULL;
    return r;
}

static float trait_f(nj_vm *vm, nj_ref o, const char *name)
{
    nj_value a[1], r;
    a[0].r = nj_string_new(vm, name);
    r.f = -99999.0f;
    if (call_val(vm, o, "org/w3c/dom/svg/SVGElement",
                 "getFloatTrait", "(Ljava/lang/String;)F", a, &r) != NJ_OK) {
        clear_exc(vm);
        return -99999.0f;
    }
    return r.f;
}

static void rect_is(nj_vm *vm, nj_ref r, float x, float y, float w, float h,
                    const char *msg)
{
    int ok = r != NULL;
    if (ok) {
        float gx, gy, gw, gh;
        gx = geom_f(vm, r, "org/w3c/dom/svg/SVGRect", "getX");
        gy = geom_f(vm, r, "org/w3c/dom/svg/SVGRect", "getY");
        gw = geom_f(vm, r, "org/w3c/dom/svg/SVGRect", "getWidth");
        gh = geom_f(vm, r, "org/w3c/dom/svg/SVGRect", "getHeight");
        ok = gx > x - 0.01f && gx < x + 0.01f &&
             gy > y - 0.01f && gy < y + 0.01f &&
             gw > w - 0.01f && gw < w + 0.01f &&
             gh > h - 0.01f && gh < h + 0.01f;
        if (!ok) printf("  rect(%s) = %.3f,%.3f %.3fx%.3f\n", msg,
                        gx, gy, gw, gh);
    }
    OK(ok, msg);
}

static void mat_is(nj_vm *vm, nj_ref m, float a, float b, float c, float d,
                   float e, float f, const char *msg)
{
    int ok = m != NULL;
    if (ok) {
        float v[6];
        int i;
        for (i = 0; i < 6; i++) {
            nj_value arg, ret;
            arg.i = i;
            ret.f = -99999.0f;
            if (call_val(vm, m, "org/w3c/dom/svg/SVGMatrix",
                         "getComponent", "(I)F", &arg, &ret) != NJ_OK ||
                nj_has_exception(vm)) {
                ok = 0;
                break;
            }
            v[i] = ret.f;
        }
        if (ok) {
            const float want[6] = {a, b, c, d, e, f};
            for (i = 0; i < 6; i++)
                if (v[i] < want[i] - 0.01f || v[i] > want[i] + 0.01f) ok = 0;
            if (!ok) printf("  mat(%s) = %.3f %.3f %.3f %.3f %.3f %.3f\n",
                            msg, v[0], v[1], v[2], v[3], v[4], v[5]);
        }
    }
    OK(ok, msg);
}

static void test_m2g_geometry(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" "
        "viewBox=\"0 0 50 50\">"
        "<g id=\"g\" transform=\"translate(10,20) scale(2)\">"
        "<rect id=\"r\" x=\"1\" y=\"2\" width=\"3\" height=\"4\" "
        "transform=\"translate(5,0)\"/>"
        "<rect id=\"hidden\" x=\"0\" y=\"0\" width=\"90\" height=\"90\" "
        "style=\"display: none\"/>"
        "</g>"
        "<g id=\"empty\"/>"
        "<path id=\"emptypath\" d=\"\"/>"
        "</svg>";
    const char *nested =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" "
        "viewBox=\"0 0 100 100\">"
        "<svg id=\"s\" x=\"10\" y=\"20\" width=\"50\" height=\"50\" "
        "viewBox=\"0 0 25 25\">"
        "<rect id=\"r2\" x=\"1\" y=\"2\" width=\"4\" height=\"6\"/>"
        "</svg></svg>";
    const char *nested_units =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"200\" "
        "viewBox=\"0 0 200 200\">"
        "<svg id=\"su\" x=\"10%\" y=\"50px\" width=\"50\" height=\"50\" "
        "viewBox=\"0 0 50 50\">"
        "<rect id=\"ru\" x=\"1\" y=\"2\" width=\"4\" height=\"6\"/>"
        "</svg></svg>";
    const char *par =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"100\" "
        "viewBox=\"0 0 50 50\" preserveAspectRatio=\"xMaxYMax meet\">"
        "<rect id=\"q\" x=\"0\" y=\"0\" width=\"10\" height=\"10\"/>"
        "</svg>";
    nj_ref img, doc, root, r, g, hr, eg, ep;

    img = new_svg_image(vm, xml);
    OK(img != NULL, "geometry fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    g = doc_by_id(vm, doc, "g");
    r = doc_by_id(vm, doc, "r");
    hr = doc_by_id(vm, doc, "hidden");
    eg = doc_by_id(vm, doc, "empty");
    ep = doc_by_id(vm, doc, "emptypath");
    OK(root && g && r && hr && eg && ep, "geometry elements found");

    rect_is(vm, geom_rect(vm, r, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"), 1, 2, 3, 4,
            "rect getBBox is local without own transform");
    rect_is(vm, geom_rect(vm, g, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"), 6, 2, 3, 4,
            "group getBBox applies child transform");
    rect_is(vm, geom_rect(vm, root, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"), 22, 24, 6, 8,
            "root getBBox applies nested transforms");
    rect_is(vm, geom_rect(vm, hr, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"), 0, 0, 90, 90,
            "display:none element still reports its own geometry bbox");
    OK(geom_rect(vm, eg, "org/w3c/dom/svg/SVGLocatableElement",
                 "getBBox") == NULL,
       "empty group getBBox returns null");
    OK(geom_rect(vm, ep, "org/w3c/dom/svg/SVGLocatableElement",
                 "getBBox") == NULL,
       "empty path getBBox returns null");
    OK(geom_rect(vm, eg, "org/w3c/dom/svg/SVGLocatableElement",
                 "getScreenBBox") == NULL,
       "empty group getScreenBBox returns null");
    {
        const char *smooth =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\">"
            "<path id=\"abs\" d=\"M0 0 C10 0 10 10 0 10 S10 10 0 20\"/>"
            "<path id=\"rel\" d=\"M0 0 c10 0 10 10 0 10 s10 0 0 10\"/>"
            "</svg>";
        nj_ref si = new_svg_image(vm, smooth);
        nj_ref sdoc = si ? get_doc(vm, si) : NULL;
        nj_ref pa = sdoc ? doc_by_id(vm, sdoc, "abs") : NULL;
        nj_ref pr = sdoc ? doc_by_id(vm, sdoc, "rel") : NULL;
        nj_ref ba = pa ? geom_rect(vm, pa, "org/w3c/dom/svg/SVGLocatableElement",
                                   "getBBox") : NULL;
        nj_ref br = pr ? geom_rect(vm, pr, "org/w3c/dom/svg/SVGLocatableElement",
                                   "getBBox") : NULL;
        OK(ba && br, "relative and absolute smooth paths have bboxes");
        if (ba && br) {
            rect_is(vm, ba,
                    geom_f(vm, br, "org/w3c/dom/svg/SVGRect", "getX"),
                    geom_f(vm, br, "org/w3c/dom/svg/SVGRect", "getY"),
                    geom_f(vm, br, "org/w3c/dom/svg/SVGRect", "getWidth"),
                    geom_f(vm, br, "org/w3c/dom/svg/SVGRect", "getHeight"),
                    "relative S/s matches absolute S/s path bbox");
        }
    }

    mat_is(vm, geom_ctm(vm, r), 4, 0, 0, 4, 40, 40,
           "rect screen CTM includes transforms and viewBox");
    mat_is(vm, geom_ctm(vm, g), 4, 0, 0, 4, 20, 40,
           "group screen CTM includes own transform");
    mat_is(vm, geom_ctm(vm, root), 2, 0, 0, 2, 0, 0,
           "root screen CTM maps viewBox to viewport");

    rect_is(vm, geom_rect(vm, r, "org/w3c/dom/svg/SVGLocatableElement",
                          "getScreenBBox"), 44, 48, 12, 16,
            "rect getScreenBBox uses full CTM");
    {
        nj_value args[2];
        nj_ref det = NULL, sm = NULL, sb = NULL;
        args[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
        args[1].r = nj_string_new(vm, "rect");
        OK(call_ref(vm, doc, "org/w3c/dom/Document", "createElementNS",
                    "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                    args, &det) == NJ_OK && det != NULL,
           "detached rect created");
        if (det) {
            sm = geom_ctm(vm, det);
            OK(sm == NULL, "detached element getScreenCTM returns null");
            if (sm) nj_root_release(vm, nj_root_mark(vm));
            if (call_ref(vm, det, "org/w3c/dom/svg/SVGLocatableElement",
                         "getScreenBBox",
                         "()Lorg/w3c/dom/svg/SVGRect;", NULL, &sb) != NJ_OK ||
                sb != NULL)
                OK(0, "detached element getScreenBBox returns null");
            else
                OK(1, "detached element getScreenBBox returns null");
        }
    }

    img = new_svg_image(vm, nested);
    OK(img != NULL, "nested svg fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        r = doc_by_id(vm, doc, "r2");
        g = doc_by_id(vm, doc, "s");
        OK(r && g, "nested elements found");
        mat_is(vm, geom_ctm(vm, g), 2, 0, 0, 2, 10, 20,
               "nested svg CTM includes x/y and viewBox");
        mat_is(vm, geom_ctm(vm, r), 2, 0, 0, 2, 10, 20,
               "rect inside nested svg inherits CTM");
        rect_is(vm, geom_rect(vm, r, "org/w3c/dom/svg/SVGLocatableElement",
                              "getScreenBBox"), 12, 24, 8, 12,
                "screen bbox inside nested svg");
        rect_is(vm, geom_rect(vm, g, "org/w3c/dom/svg/SVGLocatableElement",
                              "getBBox"), 1, 2, 4, 6,
                "nested svg getBBox is in its user space");
    }

    img = new_svg_image(vm, nested_units);
    OK(img != NULL, "nested unit-length svg fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        r = doc_by_id(vm, doc, "ru");
        g = doc_by_id(vm, doc, "su");
        OK(r && g, "nested unit-length elements found");
        mat_is(vm, geom_ctm(vm, g), 1, 0, 0, 1, 20, 50,
               "nested svg CTM resolves percentage and px x/y");
        mat_is(vm, geom_ctm(vm, r), 1, 0, 0, 1, 20, 50,
               "rect inside unit-positioned nested svg CTM");
        rect_is(vm, geom_rect(vm, r, "org/w3c/dom/svg/SVGLocatableElement",
                              "getScreenBBox"), 21, 52, 4, 6,
                "screen bbox inside unit-positioned nested svg");
    }

    img = new_svg_image(vm, par);
    OK(img != NULL, "preserveAspectRatio fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        r = doc_by_id(vm, doc, "q");
        OK(r != NULL, "par rect found");
        mat_is(vm, geom_ctm(vm, r), 2, 0, 0, 2, 100, 0,
               "xMaxYMax meet aligns viewBox to right");
        rect_is(vm, geom_rect(vm, r, "org/w3c/dom/svg/SVGLocatableElement",
                              "getScreenBBox"), 100, 0, 20, 20,
                "aligned screen bbox");
    }

    /* User-agent scale/rotate/translate apply outside the root viewBox with
     * origin pivot, and are disabled when zoomAndPan="disable". */
    {
        const char *ua_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" "
            "height=\"100\" viewBox=\"0 0 100 100\">"
            "<rect id=\"ua\" x=\"0\" y=\"0\" width=\"10\" height=\"10\"/>"
            "</svg>";
        nj_ref uimg = new_svg_image(vm, ua_xml);
        OK(uimg != NULL, "user-agent transform fixture parses");
        if (uimg) {
            nj_ref udoc = get_doc(vm, uimg);
            nj_ref uroot = get_root(vm, udoc);
            nj_ref ur = doc_by_id(vm, udoc, "ua");
            nj_ref up;
            nj_value uaargs[2];
            OK(uroot && ur, "user-agent transform elements found");
            if (uroot && ur) {
                nj_value v;
                v.f = 2.0f;
                OK(call_val(vm, uroot, "org/w3c/dom/svg/SVGSVGElement",
                            "setCurrentScale", "(F)V", &v, NULL) == NJ_OK,
                   "set currentScale 2");
                v.f = 90.0f;
                OK(call_val(vm, uroot, "org/w3c/dom/svg/SVGSVGElement",
                            "setCurrentRotate", "(F)V", &v, NULL) == NJ_OK,
                   "set currentRotate 90");
                up = NULL;
                OK(call_ref(vm, uroot, "org/w3c/dom/svg/SVGSVGElement",
                            "getCurrentTranslate", "()" D_SVGPOINT, NULL,
                            &up) == NJ_OK && up != NULL,
                   "getCurrentTranslate for UA test");
                if (up) {
                    v.f = 5.0f;
                    call_val(vm, up, "org/w3c/dom/svg/SVGPoint", "setX", "(F)V",
                             &v, NULL);
                    v.f = 7.0f;
                    call_val(vm, up, "org/w3c/dom/svg/SVGPoint", "setY", "(F)V",
                             &v, NULL);
                }
                mat_is(vm, geom_ctm(vm, ur), 0, 2, -2, 0, 5, 7,
                       "UA transform is T(translate)*S(scale)*R(rotate) "
                       "about the origin");
                rect_is(vm, geom_rect(vm, ur,
                                      "org/w3c/dom/svg/SVGLocatableElement",
                                      "getScreenBBox"),
                        -15, 7, 20, 20,
                        "screen bbox reflects UA transform");
                uaargs[0].r = nj_string_new(vm, "zoomAndPan");
                uaargs[1].r = nj_string_new(vm, "disable");
                OK(call_val(vm, uroot, "org/w3c/dom/svg/SVGElement",
                            "setTrait",
                            "(Ljava/lang/String;Ljava/lang/String;)V",
                            uaargs, NULL) == NJ_OK,
                   "zoomAndPan disable set");
                mat_is(vm, geom_ctm(vm, ur), 1, 0, 0, 1, 0, 0,
                       "zoomAndPan=disable ignores UA scale/rotate/translate");
            }
        }
    }

    /* Viewport changes update the screen mapping. */
    img = new_svg_image(vm, xml);
    if (img) {
        nj_value a[1];
        a[0].i = 200;
        OK(call_val(vm, img, "javax/microedition/m2g/SVGImage",
                    "setViewportWidth", "(I)V", a, NULL) == NJ_OK,
           "setViewportWidth succeeds");
        a[0].i = 100;
        OK(call_val(vm, img, "javax/microedition/m2g/SVGImage",
                    "setViewportHeight", "(I)V", a, NULL) == NJ_OK,
           "setViewportHeight succeeds");
        doc = get_doc(vm, img);
        r = doc_by_id(vm, doc, "r");
        mat_is(vm, geom_ctm(vm, r), 4, 0, 0, 4, 90, 40,
               "CTM tracks updated viewport dimensions");
    }

    /* Percentage and unit lengths must resolve in getBBox exactly as they do
     * for rendering and hit testing. */
    {
        const char *len_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" "
            "height=\"100\">"
            "<rect id=\"pct\" x=\"10%\" y=\"20%\" width=\"25%\" "
            "height=\"30%\"/>"
            "<rect id=\"unit\" x=\"10px\" y=\"5mm\" width=\"20px\" "
            "height=\"10px\"/>"
            "<circle id=\"circ\" cx=\"50%\" cy=\"25%\" r=\"10%\"/>"
            "<image id=\"img\" xlink:href=\"data:image/png;base64,AAAA\" "
            "x=\"5%\" y=\"10px\" width=\"10%\" height=\"20px\"/>"
            "<use id=\"uref\" xlink:href=\"#unit\" x=\"10px\" "
            "y=\"20px\"/>"
            "</svg>";
        nj_ref limg = new_svg_image(vm, len_xml);
        OK(limg != NULL, "length bbox fixture parses");
        if (limg) {
            nj_ref ldoc = get_doc(vm, limg);
            nj_ref pct = doc_by_id(vm, ldoc, "pct");
            nj_ref un = doc_by_id(vm, ldoc, "unit");
            nj_ref circ = doc_by_id(vm, ldoc, "circ");
            nj_ref imgn = doc_by_id(vm, ldoc, "img");
            nj_ref use = doc_by_id(vm, ldoc, "uref");
            OK(pct && un && circ && imgn && use,
               "length bbox elements found");
            rect_is(vm, geom_rect(vm, pct,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    10, 20, 25, 30, "bbox resolves percentage rect lengths");
            rect_is(vm, geom_rect(vm, un,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    10, 17.7165f, 20, 10,
                    "bbox resolves absolute unit rect lengths");
            rect_is(vm, geom_rect(vm, circ,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    40, 15, 20, 20,
                    "bbox resolves percentage circle center and radius");
            rect_is(vm, geom_rect(vm, imgn,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    5, 10, 10, 20,
                    "image getBBox resolves percentage and unit lengths");
            rect_is(vm, geom_rect(vm, use,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    20, 37.7165f, 20, 10,
                    "bbox resolves use x/y lengths and units");
        }
    }
}

static void test_m2g_geometry_audit(nj_vm *vm)
{
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img, doc, el, m;
    nj_value a[1], r;
    nj_status st;
    char xml[16384];
    size_t off;
    int i;

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"200\">"
        "<g><svg x=\"0\" y=\"0\" width=\"100\" height=\"100\" "
        "viewBox=\"0 0 100 100\">"
        "<rect id=\"pct\" x=\"50%\" y=\"0\" width=\"10\" height=\"10\"/>"
        "</svg></g></svg>");
    OK(img != NULL, "nested viewport fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        el = doc_by_id(vm, doc, "pct");
        OK(el != NULL, "nested viewport rect found");
        if (el)
            rect_is(vm, geom_rect(vm, el,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    50, 0, 10, 10,
                    "percentage bbox resolves against nested svg viewport");
    }

    off = (size_t)snprintf(xml, sizeof(xml),
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"400\" height=\"20\">"
        "<polyline id=\"pl\" points=\"");
    for (i = 0; i < 300 && off + 16 < sizeof(xml); i++)
        off += (size_t)snprintf(xml + off, sizeof(xml) - off, "%d,0%s",
                                i, i == 299 ? "" : " ");
    off += (size_t)snprintf(xml + off, sizeof(xml) - off,
                            "\" fill=\"none\" stroke=\"#000\"/></svg>");
    img = new_svg_image(vm, xml);
    OK(img != NULL, "long polyline fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        el = doc_by_id(vm, doc, "pl");
        OK(el != NULL, "long polyline element found");
        if (el)
            rect_is(vm, geom_rect(vm, el,
                                  "org/w3c/dom/svg/SVGLocatableElement",
                                  "getBBox"),
                    0, 0, 299, 0, "polyline bbox includes point past 128 pairs");
    }

    off = (size_t)snprintf(xml, sizeof(xml),
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">");
    for (i = 0; i < 100 && off + 64 < sizeof(xml); i++)
        off += (size_t)snprintf(xml + off, sizeof(xml) - off,
                                "<g transform=\"translate(1,0)\">");
    off += (size_t)snprintf(xml + off, sizeof(xml) - off,
                            "<rect id=\"deep\" x=\"0\" y=\"0\" width=\"1\" height=\"1\"/>");
    for (i = 0; i < 100 && off + 8 < sizeof(xml); i++)
        off += (size_t)snprintf(xml + off, sizeof(xml) - off, "</g>");
    snprintf(xml + off, sizeof(xml) - off, "</svg>");
    img = new_svg_image(vm, xml);
    OK(img != NULL, "deep nested group fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        el = doc_by_id(vm, doc, "deep");
        m = el ? geom_ctm(vm, el) : NULL;
        OK(m != NULL, "deep element has screen CTM");
        if (m) {
            a[0].i = 4;
            r.f = -1.0f;
            st = call_val(vm, m, "org/w3c/dom/svg/SVGMatrix",
                          "getComponent", "(I)F", a, &r);
            OK(st == NJ_OK && r.f > 99.99f && r.f < 100.01f,
               "screen CTM accounts for 100 nested group transforms");
        }
    }
    nj_root_release(vm, mark);
}

static void test_m2g_viewport_traits(nj_vm *vm)
{
    static const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"50%\" height=\"25%\" "
        "viewBox=\"0 0 50 25\">"
        "<rect id=\"a\" x=\"10%\" y=\"20%\" width=\"30%\" height=\"40%\" "
        "rx=\"10%\" ry=\"20%\"/>"
        "<circle id=\"c\" cx=\"20%\" cy=\"40%\" r=\"10%\"/>"
        "<line id=\"l\" x1=\"10%\" y1=\"20%\" x2=\"30%\" y2=\"40%\"/>"
        "<svg id=\"n\" x=\"0\" y=\"0\" width=\"20\" height=\"10\">"
        "<rect id=\"b\" x=\"10%\" y=\"20%\" width=\"50%\" height=\"50%\" "
        "stroke=\"red\" stroke-width=\"10%\" stroke-dashoffset=\"10%\"/>"
        "</svg></svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref doc, a, c, l, b;
    float diag, ndiag;
    OK(img != NULL, "viewport trait fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    a = doc ? doc_by_id(vm, doc, "a") : NULL;
    c = doc ? doc_by_id(vm, doc, "c") : NULL;
    l = doc ? doc_by_id(vm, doc, "l") : NULL;
    b = doc ? doc_by_id(vm, doc, "b") : NULL;
    OK(doc && a && c && l && b, "viewport trait elements found");
    if (!doc || !a || !c || !l || !b) return;

    OK(trait_f(vm, a, "x") > 4.99f && trait_f(vm, a, "x") < 5.01f,
       "percentage x trait resolves against root viewport");
    OK(trait_f(vm, a, "y") > 4.99f && trait_f(vm, a, "y") < 5.01f,
       "percentage y trait resolves against root viewport");
    OK(trait_f(vm, a, "width") > 14.99f && trait_f(vm, a, "width") < 15.01f,
       "percentage width trait resolves against root viewport");
    OK(trait_f(vm, a, "height") > 9.99f && trait_f(vm, a, "height") < 10.01f,
       "percentage height trait resolves against root viewport");
    OK(trait_f(vm, a, "rx") > 4.99f && trait_f(vm, a, "rx") < 5.01f,
       "percentage rx trait resolves against viewport width");
    OK(trait_f(vm, a, "ry") > 4.99f && trait_f(vm, a, "ry") < 5.01f,
       "percentage ry trait resolves against viewport height");
    diag = sqrtf((50.0f * 50.0f + 25.0f * 25.0f) * 0.5f);
    OK(trait_f(vm, c, "cx") > 9.99f && trait_f(vm, c, "cx") < 10.01f,
       "percentage cx trait resolves against viewport width");
    OK(trait_f(vm, c, "cy") > 9.99f && trait_f(vm, c, "cy") < 10.01f,
       "percentage cy trait resolves against viewport height");
    OK(trait_f(vm, c, "r") > diag * 0.1f - 0.01f &&
       trait_f(vm, c, "r") < diag * 0.1f + 0.01f,
       "percentage r trait resolves against normalized diagonal");
    OK(trait_f(vm, l, "x1") > 4.99f && trait_f(vm, l, "x1") < 5.01f,
       "percentage x1 trait resolves against viewport width");
    OK(trait_f(vm, l, "y1") > 4.99f && trait_f(vm, l, "y1") < 5.01f,
       "percentage y1 trait resolves against viewport height");
    OK(trait_f(vm, l, "x2") > 14.99f && trait_f(vm, l, "x2") < 15.01f,
       "percentage x2 trait resolves against viewport width");
    OK(trait_f(vm, l, "y2") > 9.99f && trait_f(vm, l, "y2") < 10.01f,
       "percentage y2 trait resolves against viewport height");

    OK(trait_f(vm, b, "x") > 1.99f && trait_f(vm, b, "x") < 2.01f,
       "nested percentage x trait resolves against nested viewport");
    OK(trait_f(vm, b, "y") > 1.99f && trait_f(vm, b, "y") < 2.01f,
       "nested percentage y trait resolves against nested viewport");
    OK(trait_f(vm, b, "width") > 9.99f && trait_f(vm, b, "width") < 10.01f,
       "nested percentage width trait resolves against nested viewport");
    OK(trait_f(vm, b, "height") > 4.99f && trait_f(vm, b, "height") < 5.01f,
       "nested percentage height trait resolves against nested viewport");
    ndiag = sqrtf((20.0f * 20.0f + 10.0f * 10.0f) * 0.5f);
    OK(trait_f(vm, b, "stroke-width") > ndiag * 0.1f - 0.01f &&
       trait_f(vm, b, "stroke-width") < ndiag * 0.1f + 0.01f,
       "nested stroke-width percentage resolves against nested viewport");
    OK(trait_f(vm, b, "stroke-dashoffset") > ndiag * 0.1f - 0.01f &&
       trait_f(vm, b, "stroke-dashoffset") < ndiag * 0.1f + 0.01f,
       "nested stroke-dashoffset percentage resolves against viewport");
    rect_is(vm, geom_rect(vm, a, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"),
            5, 5, 15, 10, "bbox resolves against percentage root viewport");
    rect_is(vm, geom_rect(vm, b, "org/w3c/dom/svg/SVGLocatableElement",
                          "getBBox"),
            2, 2, 10, 5, "bbox resolves against nested viewport");
}

static void test_m2g_resources_events(nj_vm *vm)
{
    static const nj_builtin_method hm[] = {
        {"requestResource",
         "(Ljavax/microedition/m2g/ScalableImage;Ljava/lang/String;)V",
         NJ_ACC_PUBLIC},
        {"requestCompleted",
         "(Ljava/lang/String;Ljava/io/InputStream;)V", NJ_ACC_PUBLIC},
        {"handleEvent", "(Lorg/w3c/dom/events/Event;)V", NJ_ACC_PUBLIC}
    };
    static const nj_builtin_class hclass = {
        "test/M2GHandler", "java/lang/Object", NJ_ACC_PUBLIC, NULL, 0,
        hm, 3
    };
    static const nj_builtin_method lm[] = {
        {"handleEvent", "(Lorg/w3c/dom/events/Event;)V", NJ_ACC_PUBLIC}
    };
    static const nj_builtin_class rclass = {
        "test/M2GRemover", "java/lang/Object", NJ_ACC_PUBLIC, NULL, 0,
        lm, 1
    };
    static const nj_builtin_class vclass = {
        "test/M2GVictim", "java/lang/Object", NJ_ACC_PUBLIC, NULL, 0,
        lm, 1
    };
    static const char *resxml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"10\" height=\"10\">"
        "<image xlink:href=\"res/a.png\" x=\"1\" y=\"1\" width=\"4\" height=\"4\"/>"
        "<image xlink:href=\"res/a.png\" x=\"1\" y=\"1\" width=\"4\" height=\"4\"/>"
        "<image xlink:href=\"data:image/png;base64,AAAA\" x=\"1\" y=\"1\" "
        "width=\"4\" height=\"4\"/>"
        "</svg>";
    static const char *hitxml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"240\" height=\"30\" "
        "font-size=\"2px\">"
        "<rect id=\"hit\" x=\"1px\" y=\"2px\" width=\"10px\" height=\"12px\" "
        "fill=\"red\"/>"
        "<use id=\"u\" xlink:href=\"#hit\" x=\"50\"/>"
        "<path id=\"ring\" d=\"M72 2H96V28H72Z M78 8H90V22H78Z\" "
        "fill=\"#00ff00\" fill-rule=\"evenodd\"/>"
        "<rect id=\"pct\" x=\"50%\" y=\"50%\" width=\"10%\" height=\"20%\" "
        "fill=\"blue\"/>"
        "<text id=\"anchored\" x=\"220\" y=\"20\" font-size=\"200%\" "
        "text-anchor=\"end\">ABCDEFGHIJ</text>"
        "<text id=\"unfilled\" x=\"180\" y=\"28\" font-size=\"4\" "
        "fill=\"none\" text-anchor=\"end\">ABCDEFGHIJ</text>"
        "<rect id=\"pepaint\" x=\"150\" y=\"2\" width=\"10\" height=\"10\" "
        "fill=\"none\" pointer-events=\"painted\"/>"
        "<g visibility=\"hidden\">"
        "<rect id=\"pevis\" x=\"170\" y=\"2\" width=\"10\" height=\"10\" "
        "fill=\"red\" pointer-events=\"visible\"/>"
        "<rect id=\"peall\" x=\"190\" y=\"2\" width=\"10\" height=\"10\" "
        "fill=\"red\" pointer-events=\"all\"/>"
        "</g>"
        "<line id=\"pstroke\" x1=\"5\" y1=\"24\" x2=\"35\" y2=\"24\" "
        "stroke=\"red\" stroke-width=\"10%\" pointer-events=\"stroke\"/>"
        "</svg>";
    nj_u4 mark = nj_root_mark(vm);
    nj_class *hc, *rkc, *vkc;
    nj_ref handler, img, doc, rect, listener, remover = NULL, victim = NULL;
    nj_value a[4], rv;
    nj_status st;

    hc = nj_class_create_builtin(vm, &hclass);
    OK(hc != NULL, "test ExternalResourceHandler class created");
    if (!hc) return;
    hc->methods[0].native = test_handler_request;
    hc->methods[1].native = test_handler_completed;
    hc->methods[2].native = test_handler_event;
    handler = nj_root(vm, nj_object_new(vm, hclass.name));
    OK(handler != NULL, "test handler instance created");
    if (!handler) return;
    rkc = nj_class_create_builtin(vm, &rclass);
    vkc = nj_class_create_builtin(vm, &vclass);
    OK(rkc != NULL && vkc != NULL, "remover/victim classes created");
    if (rkc) rkc->methods[0].native = test_remover_event;
    if (vkc) vkc->methods[0].native = test_victim_event;

    g_resource_calls = 0;
    g_resource_uri[0] = 0;
    img = new_svg_image_handler(vm, resxml, handler);
    OK(img != NULL, "SVG with external images parses");
    if (!img) {
        if (vm->exception) nj_clear_exception(vm);
    } else {
        OK(g_resource_calls == 1,
           "ExternalResourceHandler called once per unique non-data URI");
        OK(strcmp(g_resource_uri, "res/a.png") == 0,
           "external resource URI passed to requestResource");
        a[0].r = nj_string_new(vm, "res/a.png");
        a[1].r = NULL;
        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                      "requestCompleted",
                      "(Ljava/lang/String;Ljava/io/InputStream;)V", a, NULL);
        OK(st == NJ_OK, "requestCompleted(null) marks resource unavailable");
        a[0].r = nj_string_new(vm, "res/unknown.png");
        a[1].r = NULL;
        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                      "requestCompleted",
                      "(Ljava/lang/String;Ljava/io/InputStream;)V", a, NULL);
        OK(st == NJ_OK, "requestCompleted for unknown URI is ignored");
    }

    img = new_svg_image(vm, hitxml);
    OK(img != NULL, "hit-test fixture parses");
    if (img) {
        doc = get_doc(vm, img);
        rect = doc_by_id(vm, doc, "hit");
        OK(rect != NULL, "hit-test rect found");
        if (rect) {
            nj_class *svg = nj_class_lookup(vm, "org/w3c/dom/svg/SVGElement");
            nj_class *loc = nj_class_lookup(vm, "org/w3c/dom/svg/SVGLocatableElement");
            nj_class *animc = nj_class_lookup(vm, "org/w3c/dom/svg/SVGAnimationElement");
            nj_class *svgroot = nj_class_lookup(vm, "org/w3c/dom/svg/SVGSVGElement");
            OK(svg && nj_class_is_assignable(rect->cls, svg),
               "rect wrapper is an SVGElement");
            OK(loc && nj_class_is_assignable(rect->cls, loc),
               "rect wrapper is an SVGLocatableElement");
            OK(animc && !nj_class_is_assignable(rect->cls, animc),
               "rect wrapper is not an SVGAnimationElement");
            OK(svgroot && !nj_class_is_assignable(rect->cls, svgroot),
               "rect wrapper is not an SVGSVGElement");

            a[0].r = nj_string_new(vm, "click");
            a[1].r = handler;
            a[2].i = 0;
            st = call_val(vm, rect,
                          "org/w3c/dom/events/EventTarget",
                          "addEventListener",
                          "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                          a, NULL);
            OK(st == NJ_OK, "addEventListener(click, false) works");
            g_event_calls = 0;
            a[0].r = nj_string_new(vm, "click");
            a[1].i = 5;
            a[2].i = 6;
            st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                          "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                          a, NULL);
            OK(st == NJ_OK && g_event_calls == 1,
               "dispatchMouseEvent hits the rect under the pointer");
            a[1].i = 15;
            a[2].i = 6;
            st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                          "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                          a, NULL);
            OK(st == NJ_OK && g_event_calls == 1,
               "dispatchMouseEvent outside any shape dispatches nothing");

            a[1].r = handler;
            a[2].i = 1;
            st = call_val(vm, rect,
                          "org/w3c/dom/events/EventTarget",
                          "addEventListener",
                          "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                          a, NULL);
            OK(st != NJ_OK && is_exc_code(vm, "org/w3c/dom/DOMException", 9),
               "capture listener raises NOT_SUPPORTED_ERR");
            nj_clear_exception(vm);

            a[1].r = handler;
            a[2].i = 0;
            st = call_val(vm, rect,
                          "org/w3c/dom/events/EventTarget",
                          "removeEventListener",
                          "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                          a, NULL);
            OK(st == NJ_OK, "removeEventListener works");
            a[0].r = nj_string_new(vm, "click");
            a[1].i = 5;
            a[2].i = 6;
            st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                          "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                          a, NULL);
            OK(st == NJ_OK && g_event_calls == 1,
               "removed listener no longer runs");

            remover = nj_root(vm, nj_object_new(vm, rclass.name));
            victim = nj_root(vm, nj_object_new(vm, vclass.name));
            OK(remover != NULL && victim != NULL,
               "remover and victim listeners created");
            if (remover && victim) {
                a[0].r = nj_string_new(vm, "click");
                a[1].r = remover;
                a[2].i = 0;
                st = call_val(vm, rect,
                              "org/w3c/dom/events/EventTarget",
                              "addEventListener",
                              "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                              a, NULL);
                OK(st == NJ_OK, "remover listener registered");
                a[1].r = victim;
                st = call_val(vm, rect,
                              "org/w3c/dom/events/EventTarget",
                              "addEventListener",
                              "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                              a, NULL);
                OK(st == NJ_OK, "victim listener registered");
                g_remove_target = rect;
                g_remove_victim = victim;
                g_remove_calls = 0;
                g_victim_calls = 0;
                a[1].i = 5;
                a[2].i = 6;
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                              a, NULL);
                OK(st == NJ_OK && g_remove_calls == 1,
                   "earlier listener ran before listener removal");
                OK(g_victim_calls == 0,
                   "listener removed during dispatch is not invoked");
                g_remove_target = NULL;
                g_remove_victim = NULL;
                a[0].r = nj_string_new(vm, "click");
                a[1].r = remover;
                a[2].i = 0;
                call_val(vm, rect, "org/w3c/dom/events/EventTarget",
                         "removeEventListener",
                         "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                         a, NULL);
            }

            /* Focus events and error codes. */
            {
                static const char *focus_events[] = {
                    "DOMFocusIn", "DOMFocusOut", "DOMActivate"
                };
                int fi;
                for (fi = 0; fi < 3; fi++) {
                    a[0].r = nj_string_new(vm, focus_events[fi]);
                    a[1].r = handler;
                    a[2].i = 0;
                    st = call_val(vm, rect,
                                  "org/w3c/dom/events/EventTarget",
                                  "addEventListener",
                                  "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                  a, NULL);
                    OK(st == NJ_OK, "focus/activation listener added");
                }
                g_event_calls = 0;
                a[0].r = rect;
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "focusOn", "(Lorg/w3c/dom/svg/SVGElement;)V",
                              a, NULL);
                OK(st == NJ_OK && g_event_calls == 1,
                   "focusOn focused element dispatches DOMFocusIn");
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "focusOn", "(Lorg/w3c/dom/svg/SVGElement;)V",
                              a, NULL);
                OK(st == NJ_OK && g_event_calls == 1,
                   "focusOn same element dispatches nothing");
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "activate", "()V", NULL, NULL);
                OK(st == NJ_OK && g_event_calls == 2,
                   "activate dispatches DOMActivate to focused element");

                {
                    nj_ref img2 = new_svg_image(vm, hitxml);
                    nj_ref doc2 = img2 ? get_doc(vm, img2) : NULL;
                    nj_ref rect2 = doc2 ? doc_by_id(vm, doc2, "hit") : NULL;
                    OK(rect2 != NULL, "second document rect exists");
                    if (rect2) {
                        a[0].r = rect2;
                        st = call_val(vm, img,
                                      "javax/microedition/m2g/SVGImage",
                                      "focusOn",
                                      "(Lorg/w3c/dom/svg/SVGElement;)V",
                                      a, NULL);
                        OK(st != NJ_OK &&
                           is_exc_code(vm, "org/w3c/dom/DOMException", 4),
                           "focusOn foreign document raises WRONG_DOCUMENT_ERR");
                        clear_exc(vm);
                        OK(g_event_calls == 2,
                           "rejected focus change dispatches no focus events");
                    }
                }
                a[0].r = NULL;
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "focusOn", "(Lorg/w3c/dom/svg/SVGElement;)V",
                              a, NULL);
                OK(st == NJ_OK && g_event_calls == 3,
                   "focusOn(null) dispatches DOMFocusOut");
                st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                              "activate", "()V", NULL, NULL);
                OK(st == NJ_OK && g_event_calls == 3,
                   "activate without focus dispatches nothing");

                /* Pointer release on an animator canvas must hit-test
                 * instead of unconditionally activating the root. */
                {
                    nj_ref anim, canvas;
                    nj_value r2;
                    a[0].r = img;
                    a[1].r = NULL;
                    r2.r = NULL;
                    st = nj_call_static(vm, "javax/microedition/m2g/SVGAnimator",
                                        "createAnimator",
                                        "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
                                        a, &r2);
                    anim = r2.r;
                    if (st == NJ_OK && anim) nj_root(vm, anim);
                    canvas = NULL;
                    if (anim) {
                        st = call_ref(vm, anim, "javax/microedition/m2g/SVGAnimator",
                                      "getTargetComponent",
                                      "()Ljava/lang/Object;", NULL, &canvas);
                    }
                    OK(canvas != NULL, "animator canvas exists for pointer test");
                    if (canvas) {
                        g_event_calls = 0;
                        a[0].i = 5; a[1].i = 6;
                        st = call_val(vm, canvas, "javax/microedition/lcdui/Canvas",
                                      "pointerReleased", "(II)V", a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "canvas pointerReleased hits rect (DOMActivate)");
                        a[0].i = 15; a[1].i = 6;
                        st = call_val(vm, canvas, "javax/microedition/lcdui/Canvas",
                                      "pointerReleased", "(II)V", a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "canvas pointerReleased outside rect dispatches nothing");
                    }
                }

                /* A use instance must hit-test where its translated target
                 * is rendered, not at the target's original location. */
                {
                    nj_ref use = doc_by_id(vm, doc, "u");
                    OK(use != NULL, "use element found");
                    if (use) {
                        /* Stop the original rect's DOMActivate listener from
                         * contributing to the click counts below. */
                        a[0].r = nj_string_new(vm, "DOMActivate");
                        a[1].r = handler;
                        a[2].i = 0;
                        call_val(vm, rect,
                                 "org/w3c/dom/events/EventTarget",
                                 "removeEventListener",
                                 "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                 a, NULL);
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        st = call_val(vm, use,
                                      "org/w3c/dom/events/EventTarget",
                                      "addEventListener",
                                      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                      a, NULL);
                        OK(st == NJ_OK, "use click listener added");
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 55;
                        a[2].i = 6;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "use instance is hit at its translated position");
                        g_event_calls = 0;
                        a[1].i = 5;
                        a[2].i = 6;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 0,
                           "use is not hit at the target's original position");
                    }
                }
                {
                    nj_ref ring = doc_by_id(vm, doc, "ring");
                    OK(ring != NULL, "evenodd ring path found");
                    if (ring) {
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        st = call_val(vm, ring,
                                      "org/w3c/dom/events/EventTarget",
                                      "addEventListener",
                                      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                      a, NULL);
                        OK(st == NJ_OK, "ring click listener added");
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 74;
                        a[2].i = 15;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "evenodd path filled between outer and inner rings");
                        g_event_calls = 0;
                        a[1].i = 84;
                        a[2].i = 15;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 0,
                           "evenodd hole is not hit");
                        g_event_calls = 0;
                        a[1].i = 84;
                        a[2].i = 5;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "evenodd outer band above hole is hit");
                    }
                }
                {
                    nj_ref txt = doc_by_id(vm, doc, "anchored");
                    OK(txt != NULL, "anchored text element found");
                    if (txt) {
                        a[0].r = nj_string_new(vm, "font-size");
                        st = call_val(vm, txt, "org/w3c/dom/svg/SVGElement",
                                      "getFloatTrait", "(Ljava/lang/String;)F",
                                      a, &rv);
                        OK(st == NJ_OK && rv.f == 4.0f,
                           "getFloatTrait parses px font-size");
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        st = call_val(vm, txt,
                                      "org/w3c/dom/events/EventTarget",
                                      "addEventListener",
                                      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                      a, NULL);
                        OK(st == NJ_OK, "anchored text click listener added");
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 200;
                        a[2].i = 20;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "text-anchor=end hit box extends left of anchor");
                        g_event_calls = 0;
                        a[1].i = 221;
                        a[2].i = 20;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 0,
                           "text-anchor=end is not hit right of anchor");
                    }
                }
                {
                    nj_ref pct = doc_by_id(vm, doc, "pct");
                    OK(pct != NULL, "percentage rect found");
                    if (pct) {
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        st = call_val(vm, pct,
                                      "org/w3c/dom/events/EventTarget",
                                      "addEventListener",
                                      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                      a, NULL);
                        OK(st == NJ_OK, "percentage rect click listener added");
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 130;
                        a[2].i = 18;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 1,
                           "percentage rect is hit at its resolved position");
                        g_event_calls = 0;
                        a[1].i = 100;
                        a[2].i = 18;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 0,
                           "percentage rect is not hit outside its resolved bounds");
                    }
                }
                {
                    nj_ref hidden = doc_by_id(vm, doc, "unfilled");
                    OK(hidden != NULL, "fill=none text found");
                    if (hidden) {
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        st = call_val(vm, hidden,
                                      "org/w3c/dom/events/EventTarget",
                                      "addEventListener",
                                      "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                      a, NULL);
                        OK(st == NJ_OK, "fill=none text listener added");
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 170;
                        a[2].i = 28;
                        st = call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                      "dispatchMouseEvent", "(Ljava/lang/String;II)V",
                                      a, NULL);
                        OK(st == NJ_OK && g_event_calls == 0,
                           "fill=none text is not hit");
                    }
                }
                {
                    nj_ref painted = doc_by_id(vm, doc, "pepaint");
                    nj_ref visible = doc_by_id(vm, doc, "pevis");
                    nj_ref allpe = doc_by_id(vm, doc, "peall");
                    OK(painted && visible && allpe, "pointer-events elements found");
                    if (painted && visible && allpe) {
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        call_val(vm, painted,
                                 "org/w3c/dom/events/EventTarget",
                                 "addEventListener",
                                 "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                 a, NULL);
                        call_val(vm, visible,
                                 "org/w3c/dom/events/EventTarget",
                                 "addEventListener",
                                 "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                 a, NULL);
                        call_val(vm, allpe,
                                 "org/w3c/dom/events/EventTarget",
                                 "addEventListener",
                                 "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                 a, NULL);
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 155; a[2].i = 6;
                        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", a, NULL);
                        OK(g_event_calls == 0,
                           "painted pointer-events ignores unfilled shape");
                        a[1].i = 175;
                        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", a, NULL);
                        OK(g_event_calls == 0,
                           "visible pointer-events respects visibility hidden");
                        a[1].i = 195;
                        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", a, NULL);
                        OK(g_event_calls == 1,
                           "all pointer-events hits hidden painted shape");
                    }
                }
                {
                    nj_ref pstroke = doc_by_id(vm, doc, "pstroke");
                    OK(pstroke != NULL, "percentage stroke element found");
                    if (pstroke) {
                        nj_value gv;
                        a[0].r = nj_string_new(vm, "stroke-width");
                        gv.f = -1;
                        call_val(vm, pstroke, "org/w3c/dom/svg/SVGElement",
                                 "getFloatTrait", "(Ljava/lang/String;)F",
                                 a, &gv);
                        OK(gv.f > 17.0f && gv.f < 17.2f,
                           "percentage stroke-width resolves for trait getter");
                        a[0].r = nj_string_new(vm, "click");
                        a[1].r = handler;
                        a[2].i = 0;
                        call_val(vm, pstroke,
                                 "org/w3c/dom/events/EventTarget",
                                 "addEventListener",
                                 "(Ljava/lang/String;Lorg/w3c/dom/events/EventListener;Z)V",
                                 a, NULL);
                        g_event_calls = 0;
                        a[0].r = nj_string_new(vm, "click");
                        a[1].i = 20; a[2].i = 18;
                        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", a, NULL);
                        OK(g_event_calls == 1,
                           "percentage stroke-width widens hit band");
                        g_event_calls = 0;
                        a[1].i = 20; a[2].i = 12;
                        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", a, NULL);
                        OK(g_event_calls == 0,
                           "click outside percentage stroke band misses");
                    }
                }
            }
        }
    }
    nj_root_release(vm, mark);
    (void)listener;
    (void)rv;
}

/* The caller must hold a root mark until it has finished reading the
 * returned LCDUI image; this helper leaves its object references rooted. */
static int render_small_svg(nj_vm *vm, const char *xml, int size,
                            nj_ref *out_img, nj_ref *out_lc)
{
    nj_ref img, lc, gfx, sg;
    nj_value a[3], ret;
    img = new_svg_image(vm, xml);
    if (!img) return 0;
    img = nj_root(vm, img);
    memset(&ret, 0, sizeof(ret));
    a[0].i = size; a[1].i = size;
    if (nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                       "(II)Ljavax/microedition/lcdui/Image;", a, &ret) != NJ_OK ||
        !ret.r)
        return 0;
    lc = nj_root(vm, ret.r);
    memset(&ret, 0, sizeof(ret));
    if (nj_call(vm, lc, "javax/microedition/lcdui/Image", "getGraphics",
                "()" D_GRFX, NULL, &ret) != NJ_OK || !ret.r)
        return 0;
    gfx = nj_root(vm, ret.r);
    memset(&ret, 0, sizeof(ret));
    if (nj_call_static(vm, "javax/microedition/m2g/ScalableGraphics",
                       "createInstance",
                       "()Ljavax/microedition/m2g/ScalableGraphics;",
                       NULL, &ret) != NJ_OK || !ret.r)
        return 0;
    sg = nj_root(vm, ret.r);
    a[0].r = gfx; a[1].i = 0;
    if (nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics", "bindTarget",
                "(Ljava/lang/Object;)V", a, NULL) != NJ_OK)
        return 0;
    a[0].i = 0; a[1].i = 0; a[2].r = img;
    if (nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics", "render",
                "(IILjavax/microedition/m2g/ScalableImage;)V", a, NULL) != NJ_OK)
        return 0;
    *out_img = img;
    *out_lc = lc;
    return 1;
}

static void test_m2g_image_render(nj_vm *vm)
{
    /* 2x2 RGBA PNG: red, green / blue, transparent. */
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"12\" height=\"12\">"
        "<image xlink:href=\"data:image/png;base64,"
        "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAE0lEQVR4nGP4z8DwHwyBNIhgAAA/"
        "0gX7yxemzgAAAABJRU5ErkJggg==\" x=\"1\" y=\"1\" width=\"10\" height=\"10\"/>"
        "</svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref sg = NULL, lcimg = NULL, gfx = NULL;
    nj_value args[3], ret;
    nj_status st;
    int w = 0, h = 0;
    nj_u4 *px;
    nj_u4 bg;

    OK(img != NULL, "image fixture parses");
    st = nj_call_static(vm, "javax/microedition/m2g/ScalableGraphics",
                        "createInstance", "()Ljavax/microedition/m2g/ScalableGraphics;",
                        NULL, &ret);
    OK(st == NJ_OK && ret.r != NULL, "ScalableGraphics instance for image test");
    sg = ret.r;
    args[0].i = 20;
    args[1].i = 20;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                        "(II)Ljavax/microedition/lcdui/Image;", args, &ret);
    OK(st == NJ_OK && ret.r != NULL, "LCDUI image for SVG image render");
    lcimg = ret.r;
    ret.r = NULL;
    st = nj_call(vm, lcimg, "javax/microedition/lcdui/Image", "getGraphics",
                 "()" D_GRFX, NULL, &ret);
    OK(st == NJ_OK && ret.r != NULL, "LCDUI graphics for SVG image render");
    gfx = ret.r;
    if (img && sg && lcimg && gfx) {
        px = nj_midp_image_pixels(vm, lcimg);
        bg = px ? px[0] : 0;
        args[0].r = gfx;
        OK(nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                   "bindTarget", "(Ljava/lang/Object;)V", args, NULL) == NJ_OK,
           "bind image-render target");
        args[0].i = 0;
        args[1].i = 0;
        args[2].r = img;
        OK(nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                   "render", "(IILjavax/microedition/m2g/ScalableImage;)V",
                   args, NULL) == NJ_OK,
           "render SVG with embedded image");
        OK(nj_midp_image_size(vm, lcimg, &w, &h) == 1 && w == 20 && h == 20,
           "rendered image dimensions");
        px = nj_midp_image_pixels(vm, lcimg);
        OK(px != NULL, "rendered pixel buffer readable");
        if (px) {
            OK(px[0] == bg, "pixel outside image stays untouched");
            OK((px[2 * 20 + 2] >> 24) == 255u &&
               ((px[2 * 20 + 2] >> 16) & 255u) == 255u &&
               ((px[2 * 20 + 2] >> 8) & 255u) == 0u,
               "image pixel red");
            OK((px[2 * 20 + 8] >> 24) == 255u &&
               ((px[2 * 20 + 8] >> 8) & 255u) == 255u,
               "image pixel green");
            OK((px[8 * 20 + 2] >> 24) == 255u &&
               (px[8 * 20 + 2] & 255u) == 255u,
               "image pixel blue");
            OK(px[8 * 20 + 8] == bg, "transparent image pixel leaves background");
        }
    }

    /* A wide stroked line must actually be rendered with its width. */
    {
        const char *stroke_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
            "<line x1=\"2\" y1=\"10\" x2=\"18\" y2=\"10\" stroke=\"#ff0000\" "
            "stroke-width=\"6\"/></svg>";
        nj_ref simg = new_svg_image(vm, stroke_xml);
        nj_ref slc = NULL, sg2 = NULL, g2 = NULL;
        nj_value sa[2];
        if (simg) {
            sa[0].i = 20; sa[1].i = 20; ret.r = NULL;
            OK(nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                              "(II)Ljavax/microedition/lcdui/Image;", sa, &ret) == NJ_OK &&
               ret.r != NULL, "LCDUI image for stroke-width render");
            slc = ret.r;
            if (slc) {
                ret.r = NULL;
                OK(nj_call(vm, slc, "javax/microedition/lcdui/Image", "getGraphics",
                           "()" D_GRFX, NULL, &ret) == NJ_OK && ret.r != NULL,
                   "graphics for stroke-width render");
                g2 = ret.r;
            }
            if (slc && g2) {
                ret.r = NULL;
                OK(nj_call_static(vm, "javax/microedition/m2g/ScalableGraphics",
                                  "createInstance",
                                  "()Ljavax/microedition/m2g/ScalableGraphics;",
                                  NULL, &ret) == NJ_OK && ret.r != NULL,
                   "ScalableGraphics for stroke render");
                sg2 = ret.r;
            }
            if (sg2 && g2) {
                sa[0].r = g2; sa[1].i = 0;
                OK(nj_call(vm, sg2, "javax/microedition/m2g/ScalableGraphics",
                           "bindTarget", "(Ljava/lang/Object;)V", sa, NULL) == NJ_OK,
                   "bind stroke-width render target");
                sa[0].i = 0; sa[1].i = 0;
                nj_value rargs[3];
                rargs[0].i = 0; rargs[1].i = 0; rargs[2].r = simg;
                OK(nj_call(vm, sg2, "javax/microedition/m2g/ScalableGraphics",
                           "render", "(IILjavax/microedition/m2g/ScalableImage;)V",
                           rargs, NULL) == NJ_OK,
                   "render stroke-width SVG");
                px = nj_midp_image_pixels(vm, slc);
                if (px) {
                    int yy, rows = 0;
                    for (yy = 0; yy < 20; yy++) {
                        nj_u4 p = px[yy * 20 + 10];
                        if ((p & 0x00ff0000u) > 0x00800000u &&
                            (p & 0x0000ff00u) < 0x00008000u)
                            rows++;
                    }
                    OK(rows >= 4, "stroke-width=6 renders a thick red line");
                }
            }
        }
    }

    /* A percentage stroke-width resolves against the viewport diagonal. */
    {
        static const char *pct_stroke_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
            "<line x1=\"2\" y1=\"10\" x2=\"18\" y2=\"10\" stroke=\"#ff0000\" "
            "stroke-width=\"50%\"/></svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref pimg = NULL, plc = NULL;
        if (render_small_svg(vm, pct_stroke_xml, 20, &pimg, &plc)) {
            nj_u4 *ppx = nj_midp_image_pixels(vm, plc);
            if (ppx) {
                int yy, rows = 0;
                for (yy = 0; yy < 20; yy++) {
                    nj_u4 p = ppx[yy * 20 + 10];
                    if ((p & 0x00ff0000u) > 0x00800000u &&
                        (p & 0x0000ff00u) < 0x00008000u)
                        rows++;
                }
                OK(rows >= 6,
                   "percentage stroke-width renders a wide stroke");
            }
        }
        nj_root_release(vm, m);
    }

    /* Compound paths must honor fill-rule: the small square is a hole with
     * evenodd but is filled with the default nonzero rule. */
    {
        static const char *path_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
            "<path fill=\"#00ff00\" fill-rule=\"evenodd\" "
            "d=\"M2 2 H18 V18 H2 Z M6 6 H14 V14 H6 Z\"/></svg>";
        static const char *path_nz_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
            "<path fill=\"#00ff00\" "
            "d=\"M2 2 H18 V18 H2 Z M6 6 H14 V14 H6 Z\"/></svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        if (render_small_svg(vm, path_xml, 20, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            OK(p != NULL, "evenodd path pixels readable");
            if (p) {
                nj_u4 bgp = p[0];
                nj_u4 ring = p[10 * 20 + 4];
                OK(((ring >> 8) & 0xffu) > 0x80u &&
                   ((ring >> 16) & 0xffu) < 0x80u,
                   "evenodd outer ring is filled green");
                OK(p[10 * 20 + 10] == bgp,
                   "evenodd inner square is a hole");
            }
        }
        nj_root_release(vm, m);
        m = nj_root_mark(vm);
        if (render_small_svg(vm, path_nz_xml, 20, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            OK(p != NULL, "nonzero path pixels readable");
            if (p) {
                nj_u4 center = p[10 * 20 + 10];
                OK(((center >> 8) & 0xffu) > 0x80u &&
                   ((center >> 16) & 0xffu) < 0x80u,
                   "nonzero inner square stays filled");
            }
        }
        nj_root_release(vm, m);
    }

    /* font-size must select a larger LCDUI font and produce more ink. */
    {
        static const char *small_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\">MMMM</text></svg>";
        static const char *large_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\" font-size=\"24\">MMMM</text>"
            "</svg>";
        static const char *large_px_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4px\" y=\"20px\" fill=\"#000000\" font-size=\"24px\">MMMM</text>"
            "</svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        int ink_small = -1, ink_large = -1, ink_px = -1;
        if (render_small_svg(vm, small_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_small = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_small++;
            }
        }
        nj_root_release(vm, m);
        m = nj_root_mark(vm);
        if (render_small_svg(vm, large_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_large = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_large++;
            }
        }
        nj_root_release(vm, m);
        OK(ink_small > 0, "text renders visible glyphs");
        OK(ink_large > ink_small, "font-size=24 increases rendered ink");
        m = nj_root_mark(vm);
        if (render_small_svg(vm, large_px_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_px = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_px++;
            }
        }
        nj_root_release(vm, m);
        OK(ink_px == ink_large, "px units on text and font-size are honoured");
    }

    /* Numeric and keyword font weights must select the bold font. */
    {
        static const char *normal_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\" font-weight=\"400\">"
            "MMMM</text></svg>";
        static const char *bold_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\" font-weight=\"bold\">"
            "MMMM</text></svg>";
        static const char *num_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\" font-weight=\"700\">"
            "MMMM</text></svg>";
        nj_u4 m;
        nj_ref simg = NULL, slc = NULL;
        int ink_normal = -1, ink_bold = -1, ink_num = -1;
        m = nj_root_mark(vm);
        if (render_small_svg(vm, normal_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_normal = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_normal++;
            }
        }
        nj_root_release(vm, m);
        m = nj_root_mark(vm);
        if (render_small_svg(vm, bold_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_bold = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_bold++;
            }
        }
        nj_root_release(vm, m);
        m = nj_root_mark(vm);
        if (render_small_svg(vm, num_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                int i, n = 40 * 40;
                ink_num = 0;
                for (i = 0; i < n; i++)
                    if (p[i] != p[0]) ink_num++;
            }
        }
        nj_root_release(vm, m);
        OK(ink_normal > 0 && ink_bold > ink_normal,
           "font-weight=bold increases rendered ink");
        OK(ink_num == ink_bold, "numeric font-weight=700 matches bold");
    }

    /* Text inside a tspan must be parsed and rendered as part of <text>. */
    {
        static const char *tspan_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"80\" height=\"40\">"
            "<text x=\"4\" y=\"20\" fill=\"#000000\">A"
            "<tspan fill=\"#ff0000\">B</tspan>C</text></svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        int ok = render_small_svg(vm, tspan_xml, 40, &simg, &slc);
        OK(ok, "tspan text parses and renders");
        if (ok) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            int i, ink = 0;
            if (p) {
                for (i = 0; i < 40 * 40; i++)
                    if (p[i] != p[0]) ink++;
            }
            OK(ink > 0, "tspan text produces visible glyphs");
        }
        nj_root_release(vm, m);
    }

    /* <title>/<desc> may contain text and must not fail parsing. */
    {
        static const char *desc_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"20\">"
            "<title>Example title</title><desc>Example description</desc>"
            "<rect x=\"2\" y=\"2\" width=\"10\" height=\"10\" fill=\"#000000\"/>"
            "</svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        OK(render_small_svg(vm, desc_xml, 20, &simg, &slc),
           "title and desc text parse and render");
        nj_root_release(vm, m);
    }

    /* Length attributes accept CSS/SVG units such as px. */
    {
        static const char *unit_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20px\" height=\"20px\">"
            "<rect x=\"2px\" y=\"2px\" width=\"10px\" height=\"10px\" fill=\"#000000\"/>"
            "</svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        int ok = render_small_svg(vm, unit_xml, 20, &simg, &slc);
        int ink = 0;
        OK(ok, "px units on root/rect attributes parse and render");
        if (ok) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            int i;
            if (p) for (i = 0; i < 20 * 20; i++) if (p[i] != p[0]) ink++;
        }
        OK(ink > 0, "px-unit rect produces visible pixels");
        nj_root_release(vm, m);
    }

    /* Percentage coordinates and sizes resolve against the viewport. */
    {
        static const char *pct_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
            "<rect x=\"50%\" y=\"50%\" width=\"25%\" height=\"25%\" "
            "fill=\"#000000\"/></svg>";
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        int ok = render_small_svg(vm, pct_xml, 40, &simg, &slc);
        nj_u4 *p = NULL;
        OK(ok, "percentage rect parses and renders");
        if (ok) p = nj_midp_image_pixels(vm, slc);
        OK(ok && p && p[20 * 40 + 20] != p[0],
           "percentage rect renders at resolved viewport position");
        nj_root_release(vm, m);
    }

    /* Unit-suffixed coordinates must position text identically. */
    {
        static const char *plain_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
            "<text x=\"9\" y=\"22\" fill=\"#000000\">A</text></svg>";
        static const char *unit_xml =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
            "<text x=\"9px\" y=\"22px\" fill=\"#000000\">A</text></svg>";
        static nj_u4 plain_px[40 * 40], unit_px[40 * 40];
        nj_u4 m = nj_root_mark(vm);
        nj_ref simg = NULL, slc = NULL;
        int ok_plain = 0, ok_unit = 0;
        if (render_small_svg(vm, plain_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                memcpy(plain_px, p, sizeof(plain_px));
                ok_plain = 1;
            }
        }
        nj_root_release(vm, m);
        m = nj_root_mark(vm);
        if (render_small_svg(vm, unit_xml, 40, &simg, &slc)) {
            nj_u4 *p = nj_midp_image_pixels(vm, slc);
            if (p) {
                memcpy(unit_px, p, sizeof(unit_px));
                ok_unit = 1;
            }
        }
        nj_root_release(vm, m);
        OK(ok_plain && ok_unit && memcmp(plain_px, unit_px, sizeof(plain_px)) == 0,
           "px units on text coordinates render identically");
    }
}


static float anim_f(nj_vm *vm, nj_ref el, const char *name)
{
    nj_value a[1], r;
    a[0].r = nj_string_new(vm, name);
    r.f = -99999.0f;
    if (call_val(vm, el, "org/w3c/dom/svg/SVGElement", "getFloatTrait",
                 "(Ljava/lang/String;)F", a, &r) != NJ_OK)
        return -99999.0f;
    return r.f;
}

static int anim_rgb(nj_vm *vm, nj_ref el, const char *name,
                    int *rr, int *gg, int *bb)
{
    nj_value a[1], r;
    a[0].r = nj_string_new(vm, name);
    r.r = NULL;
    if (call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getRGBColorTrait",
                 "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGRGBColor;",
                 a, &r.r) != NJ_OK || !r.r)
        return 0;
    {
        nj_value c;
        c.i = 0;
        call_val(vm, r.r, "org/w3c/dom/svg/SVGRGBColor", "getRed", "()I",
                 NULL, &c);
        *rr = c.i;
        call_val(vm, r.r, "org/w3c/dom/svg/SVGRGBColor", "getGreen", "()I",
                 NULL, &c);
        *gg = c.i;
        call_val(vm, r.r, "org/w3c/dom/svg/SVGRGBColor", "getBlue", "()I",
                 NULL, &c);
        *bb = c.i;
    }
    return 1;
}

static float anim_mat(nj_vm *vm, nj_ref el, int idx)
{
    nj_value a[1], r;
    nj_ref mat = NULL;
    a[0].r = nj_string_new(vm, "transform");
    r.r = NULL;
    if (call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getMatrixTrait",
                 "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGMatrix;", a,
                 &mat) != NJ_OK || !mat)
        return -99999.0f;
    a[0].i = idx;
    r.f = -99999.0f;
    if (call_val(vm, mat, "org/w3c/dom/svg/SVGMatrix", "getComponent",
                 "(I)F", a, &r) != NJ_OK)
        return -99999.0f;
    return r.f;
}

static void test_m2g_animation(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<rect id=\"r\" x=\"0\" y=\"2\" fill=\"#000000\" width=\"1\" height=\"1\">"
        "<animate id=\"ax\" attributeName=\"x\" from=\"0\" to=\"10\" dur=\"2s\" fill=\"freeze\"/>"
        "<animateColor id=\"ac\" attributeName=\"fill\" from=\"#000000\" to=\"#ffffff\" dur=\"2s\" fill=\"freeze\"/>"
        "<animateTransform id=\"at\" attributeName=\"transform\" type=\"translate\" from=\"0,0\" to=\"10,20\" dur=\"2s\" fill=\"freeze\"/>"
        "<set id=\"si\" attributeName=\"y\" to=\"7\" begin=\"indefinite\" dur=\"1s\"/>"
        "<set id=\"sg\" attributeName=\"fill\" to=\"#00ff00\" begin=\"3s\" dur=\"1s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"r2\" x=\"0\" y=\"0\" fill=\"#000000\" width=\"1\" height=\"1\">"
        "<animate id=\"ae\" attributeName=\"x\" from=\"0\" to=\"100\" dur=\"10s\" end=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "</svg>";
    nj_ref img, doc, root, r, ax, si, r2;
    nj_value a[2], v;
    nj_status st;
    nj_ref js = NULL, mat = NULL;

    img = new_svg_image(vm, xml);
    OK(img != NULL, "animation fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    r = doc_by_id(vm, doc, "r");
    r2 = doc_by_id(vm, doc, "r2");
    ax = doc_by_id(vm, doc, "ax");
    si = doc_by_id(vm, doc, "si");
    OK(root && r && r2 && ax && si, "animation elements found");
    if (!root || !r) return;

    /* t = 0 */
    OK(anim_f(vm, r, "x") > -0.01f && anim_f(vm, r, "x") < 0.01f,
       "animate x at t=0 is 0");
    {
        int cr = -1, cg = -1, cb = -1;
        OK(anim_rgb(vm, r, "fill", &cr, &cg, &cb) && cr == 0 && cg == 0 && cb == 0,
           "animateColor fill at t=0 is black");
    }

    /* t = 1 */
    a[0].f = 1.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, r, "x") > 4.99f && anim_f(vm, r, "x") < 5.01f,
       "animate x at t=1 is 5");
    {
        int cr = -1, cg = -1, cb = -1;
        OK(anim_rgb(vm, r, "fill", &cr, &cg, &cb) &&
           cr >= 127 && cr <= 128 && cg >= 127 && cg <= 128 &&
           cb >= 127 && cb <= 128, "animateColor fill at t=1 is gray");
    }
    a[0].r = nj_string_new(vm, "transform");
    mat = NULL;
    call_ref(vm, r, "org/w3c/dom/svg/SVGElement", "getMatrixTrait",
             "(Ljava/lang/String;)Lorg/w3c/dom/svg/SVGMatrix;", a, &mat);
    OK(mat != NULL, "animateTransform produces matrix at t=1");
    if (mat) {
        a[0].i = 4; v.f = -1;
        call_val(vm, mat, "org/w3c/dom/svg/SVGMatrix", "getComponent",
                 "(I)F", a, &v);
        OK(v.f > 4.9f && v.f < 5.1f, "animateTransform e at t=1 is 5");
        a[0].i = 5; v.f = -1;
        call_val(vm, mat, "org/w3c/dom/svg/SVGMatrix", "getComponent",
                 "(I)F", a, &v);
        OK(v.f > 9.9f && v.f < 10.1f, "animateTransform f at t=1 is 10");
    }

    /* t = 2: freeze values. */
    a[0].f = 2.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, r, "x") > 9.99f && anim_f(vm, r, "x") < 10.01f,
       "animate x at t=2 is 10");
    OK(r2 && anim_f(vm, r2, "x") > 19.99f && anim_f(vm, r2, "x") < 20.01f,
       "animate end freezes at value at end time");

    /* t = 3.5: delayed set overrides fill (order in doc puts it last). */
    a[0].f = 3.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    {
        int cr = -1, cg = -1, cb = -1;
        OK(anim_rgb(vm, r, "fill", &cr, &cg, &cb) &&
           cr == 0 && cg == 255 && cb == 0,
           "delayed set fill at t=3.5 is green");
    }
    OK(r2 && anim_f(vm, r2, "x") > 19.99f && anim_f(vm, r2, "x") < 20.01f,
       "animate end freezes at value at end time");

    /* beginElementAt/endElementAt on an indefinite set. */
    a[0].f = 0.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, r, "y") > 1.99f && anim_f(vm, r, "y") < 2.01f,
       "base y before begin");
    if (ax) {
        a[0].f = 0.0f;
        st = call_val(vm, si, "org/w3c/dom/svg/SVGAnimationElement",
                      "beginElementAt", "(F)V", a, NULL);
        OK(st == NJ_OK, "beginElementAt succeeds");
        a[0].f = 0.25f;
        call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
                 "(F)V", a, NULL);
        OK(anim_f(vm, r, "y") > 6.99f && anim_f(vm, r, "y") < 7.01f,
           "indefinite set becomes active after beginElementAt");
        a[0].f = 0.0f;
        st = call_val(vm, si, "org/w3c/dom/svg/SVGAnimationElement",
                      "endElementAt", "(F)V", a, NULL);
        OK(st == NJ_OK, "endElementAt succeeds");
        OK(anim_f(vm, r, "y") > 1.99f && anim_f(vm, r, "y") < 2.01f,
           "endElementAt removes set override");
    }
    nj_clear_exception(vm);
}


static void test_m2g_smil_regressions(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<rect id=\"rv\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" values=\"0;10;20\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rc\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" begin=\"00:02\" dur=\"00:02\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"re\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate id=\"be\" attributeName=\"x\" begin=\"indefinite\" from=\"0\" to=\"10\" dur=\"10s\"/>"
        "</rect>"
        "<rect id=\"rs\" x=\"0\" width=\"1\" height=\"1\">"
        "<set attributeName=\"x\" to=\"5\" dur=\"1s\" repeatCount=\"indefinite\"/>"
        "</rect>"
        "<rect id=\"rb\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" from=\"5\" by=\"10\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rt\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" to=\"10\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rcol\" fill=\"#000000\" width=\"1\" height=\"1\">"
        "<animateColor attributeName=\"fill\" to=\"#ffffff\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rby\" fill=\"#000000\" width=\"1\" height=\"1\">"
        "<animateColor attributeName=\"fill\" by=\"#303030\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rm\" width=\"1\" height=\"1\">"
        "<animateTransform attributeName=\"transform\" type=\"translate\" "
        "from=\"translate(0)\" to=\"translate(10,20)\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rsk\" width=\"1\" height=\"1\">"
        "<animateTransform attributeName=\"transform\" type=\"skewX\" "
        "from=\"0\" to=\"45\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rk\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" values=\"0;10;20\" "
        "keyTimes=\"0;0.8;1\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rd\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" values=\"0;10;20\" calcMode=\"discrete\" "
        "keyTimes=\"0;0.25;0.5\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rsp\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" calcMode=\"spline\" "
        "keyTimes=\"0;1\" keySplines=\"0.42 0 0.58 1\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rp\" x=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" values=\"0;10;30\" calcMode=\"paced\" "
        "dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"rclick\" x=\"3\" y=\"3\" width=\"10\" height=\"10\" fill=\"#000000\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" begin=\"click\" "
        "dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "</svg>";
    nj_ref img, doc, root, rv, rc, re, be, rs, rb, rt, rcol, rby, rm, rsk;
    nj_ref rk, rd, rsp, rp, rclick;
    nj_value a[1], ret;
    nj_status st;
    int cr, cg, cb;

    img = new_svg_image(vm, xml);
    OK(img != NULL, "SMIL regression fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    rv = doc_by_id(vm, doc, "rv");
    rc = doc_by_id(vm, doc, "rc");
    re = doc_by_id(vm, doc, "re");
    be = doc_by_id(vm, doc, "be");
    rs = doc_by_id(vm, doc, "rs");
    rb = doc_by_id(vm, doc, "rb");
    rt = doc_by_id(vm, doc, "rt");
    rcol = doc_by_id(vm, doc, "rcol");
    rby = doc_by_id(vm, doc, "rby");
    rm = doc_by_id(vm, doc, "rm");
    rsk = doc_by_id(vm, doc, "rsk");
    rk = doc_by_id(vm, doc, "rk");
    rd = doc_by_id(vm, doc, "rd");
    rsp = doc_by_id(vm, doc, "rsp");
    rp = doc_by_id(vm, doc, "rp");
    rclick = doc_by_id(vm, doc, "rclick");
    OK(root && rv && rc && re && be && rs && rb && rt && rcol && rby &&
       rm && rsk && rk && rd && rsp && rp && rclick,
       "SMIL regression elements found");
    if (!root || !rv || !re || !be || !rc) return;

    /* beginElementAt(0)/endElementAt(0) at the same document time. */
    a[0].f = 0.0f;
    st = call_val(vm, be, "org/w3c/dom/svg/SVGAnimationElement",
                  "beginElementAt", "(F)V", a, NULL);
    OK(st == NJ_OK, "same-time beginElementAt accepted");
    st = call_val(vm, be, "org/w3c/dom/svg/SVGAnimationElement",
                  "endElementAt", "(F)V", a, NULL);
    OK(st == NJ_OK, "same-time endElementAt accepted");

    /* t = 0.5 */
    a[0].f = 0.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, rv, "x") > 4.99f && anim_f(vm, rv, "x") < 5.01f,
       "values list interpolates within first segment");
    OK(anim_f(vm, rc, "x") > -0.01f && anim_f(vm, rc, "x") < 0.01f,
       "clock begin keeps clock animation inactive before 2s");
    OK(anim_f(vm, rt, "x") > 2.49f && anim_f(vm, rt, "x") < 2.51f,
       "to-only numeric animation starts at default underlying value");
    OK(anim_rgb(vm, rcol, "fill", &cr, &cg, &cb) &&
       cr >= 63 && cr <= 64 && cg >= 63 && cg <= 64 &&
       cb >= 63 && cb <= 64,
       "to-only color animation starts from default fill black");
    OK(anim_rgb(vm, rby, "fill", &cr, &cg, &cb) &&
       cr >= 11 && cr <= 12 && cg >= 11 && cg <= 12 && cb >= 11 && cb <= 12,
       "color by animation adds to underlying color");
    OK(anim_f(vm, rm, "x") != -99999.0f, "translate transform exists");
    OK(anim_f(vm, rk, "x") > 3.11f && anim_f(vm, rk, "x") < 3.14f,
       "keyTimes remaps values interpolation");
    OK(anim_f(vm, rd, "x") > 9.99f && anim_f(vm, rd, "x") < 10.01f,
       "discrete keyTimes selects third value at 0.25");
    OK(anim_f(vm, rsp, "x") > 1.0f && anim_f(vm, rsp, "x") < 1.7f,
       "keySplines eases spline interpolation");
    OK(anim_f(vm, rp, "x") > 7.49f && anim_f(vm, rp, "x") < 7.51f,
       "paced interpolation weights value gaps equally");
    OK(anim_f(vm, rclick, "x") > 2.99f && anim_f(vm, rclick, "x") < 3.01f,
       "click-triggered animation is inactive before click");
    {
        nj_value ta[1];
        ta[0].f = 0.0f;
        call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
                 "(F)V", ta, NULL);
    }
    {
        nj_value ca[3];
        ca[0].r = nj_string_new(vm, "click");
        ca[1].i = 5; ca[2].i = 5;
        call_val(vm, img, "javax/microedition/m2g/SVGImage",
                 "dispatchMouseEvent", "(Ljava/lang/String;II)V", ca, NULL);
    }
    OK(anim_f(vm, rclick, "x") > -0.01f && anim_f(vm, rclick, "x") < 0.01f,
       "click on target begins SMIL animation");
    {
        nj_value ta[1];
        ta[0].f = 1.0f;
        call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
                 "(F)V", ta, NULL);
    }
    OK(anim_f(vm, rclick, "x") > 4.99f && anim_f(vm, rclick, "x") < 5.01f,
       "click-triggered animation advances from click time");
    {
        nj_value ta[1];
        ta[0].f = 0.0f;
        call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
                 "(F)V", ta, NULL);
    }

    /* t = 1 */
    a[0].f = 1.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, rv, "x") > 9.99f && anim_f(vm, rv, "x") < 10.01f,
       "values list at middle element is 10");
    OK(anim_f(vm, re, "x") > -0.01f && anim_f(vm, re, "x") < 0.01f,
       "same-time endElementAt removes animation override");
    OK(anim_f(vm, rb, "x") > 9.99f && anim_f(vm, rb, "x") < 10.01f,
       "from plus by animates from+by midpoint");
    OK(anim_mat(vm, rm, 4) > 4.99f && anim_mat(vm, rm, 4) < 5.01f &&
       anim_mat(vm, rm, 5) > 9.99f && anim_mat(vm, rm, 5) < 10.01f,
       "translate from/to with differing component counts interpolates");
    OK(anim_mat(vm, rsk, 2) > 0.41f && anim_mat(vm, rsk, 2) < 0.42f &&
       anim_mat(vm, rsk, 4) > -0.01f && anim_mat(vm, rsk, 4) < 0.01f,
       "skewX animateTransform interpolates angle");

    /* t = 2 */
    a[0].f = 2.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, rv, "x") > 19.99f && anim_f(vm, rv, "x") < 20.01f,
       "values list reaches final element");
    OK(anim_f(vm, rc, "x") > -0.01f && anim_f(vm, rc, "x") < 0.01f,
       "clock begin animation starts at 2s");
    OK(anim_f(vm, rs, "x") > 4.99f && anim_f(vm, rs, "x") < 5.01f,
       "set with indefinite repeat remains active");
    OK(anim_f(vm, rb, "x") > 14.99f && anim_f(vm, rb, "x") < 15.01f,
       "from plus by reaches from+by");
    OK(anim_f(vm, rt, "x") > 9.99f && anim_f(vm, rt, "x") < 10.01f,
       "to-only numeric animation reaches to value");
    OK(anim_rgb(vm, rcol, "fill", &cr, &cg, &cb) &&
       cr == 255 && cg == 255 && cb == 255,
       "to-only color animation reaches white");
    OK(anim_rgb(vm, rby, "fill", &cr, &cg, &cb) &&
       cr == 48 && cg == 48 && cb == 48,
       "color by animation reaches underlying+by");
    OK(anim_mat(vm, rm, 4) > 9.99f && anim_mat(vm, rm, 4) < 10.01f &&
       anim_mat(vm, rm, 5) > 19.99f && anim_mat(vm, rm, 5) < 20.01f,
       "translate transform reaches endpoint");
    OK(anim_mat(vm, rsk, 2) > 0.99f && anim_mat(vm, rsk, 2) < 1.01f,
       "skewX transform reaches 45 degrees");

    /* t = 3: clock-duration animation is mid-way. */
    a[0].f = 3.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, rc, "x") > 4.99f && anim_f(vm, rc, "x") < 5.01f,
       "clock begin/duration animation interpolates at 3s");

    /* t = 4: clock animation ends frozen. */
    a[0].f = 4.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, rc, "x") > 9.99f && anim_f(vm, rc, "x") < 10.01f,
       "clock duration animation freezes at endpoint");
    (void)ret;
}

static void test_m2g_smil_audit(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\">"
        "<rect id=\"sp\" x=\"0\" y=\"0\" width=\"10\" height=\"10\" "
        "fill=\"#0000ff\" style=\"fill:#ff0000\">"
        "<animate attributeName=\"fill\" from=\"#00ff00\" to=\"#00ff00\" "
        "dur=\"2s\" fill=\"freeze\"/></rect>"
        "<rect id=\"disc\" x=\"0\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" dur=\"2s\" "
        "calcMode=\"discrete\" fill=\"freeze\"/></rect>"
        "<rect id=\"lenpx\" x=\"0\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" from=\"10px\" to=\"20px\" dur=\"2s\" "
        "fill=\"freeze\"/></rect>"
        "<rect id=\"lenpct\" x=\"0\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" from=\"10%\" to=\"20%\" dur=\"2s\" "
        "fill=\"freeze\"/></rect>"
        "<rect id=\"many\" x=\"0\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" dur=\"20s\" fill=\"freeze\" "
        "values=\"0;1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17;18;19;20\"/>"
        "</rect>"
        "<rect id=\"trim\" x=\"0\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" dur=\"2s\" "
        "calcMode=\"discrete \" fill=\"freeze \"/></rect>"
        "<rect id=\"tf\" x=\"0\" y=\"0\" width=\"10\" height=\"10\" "
        "transform=\"translate(0,0)\">"
        "<animateTransform attributeName=\"transform\" type=\"translate \" "
        "from=\"translate(10)\" by=\"20 30\" dur=\"2s\" fill=\"freeze\"/>"
        "</rect>"
        "<rect id=\"dyn\" x=\"1\" y=\"0\" width=\"10\" height=\"10\">"
        "<animate attributeName=\"x\" from=\"1\" to=\"9\" dur=\"2s\" "
        "fill=\"freeze\"/></rect>"
        "</svg>";
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img = new_svg_image(vm, xml), doc, root;
    nj_ref sp, disc, lenpx, lenpct, many, trim, tf, dyn, an;
    nj_value a[1];
    int cr = -1, cg = -1, cb = -1;

    OK(img != NULL, "SMIL audit fixture parses");
    if (!img) { nj_root_release(vm, mark); return; }
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    sp = doc_by_id(vm, doc, "sp");
    disc = doc_by_id(vm, doc, "disc");
    lenpx = doc_by_id(vm, doc, "lenpx");
    lenpct = doc_by_id(vm, doc, "lenpct");
    many = doc_by_id(vm, doc, "many");
    trim = doc_by_id(vm, doc, "trim");
    tf = doc_by_id(vm, doc, "tf");
    dyn = doc_by_id(vm, doc, "dyn");
    OK(root && sp && disc && lenpx && lenpct && many && trim && tf && dyn,
       "SMIL audit elements found");
    if (!root || !sp || !disc || !lenpx || !lenpct || !many || !trim ||
        !tf || !dyn) { nj_root_release(vm, mark); return; }

    a[0].f = 0.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_rgb(vm, sp, "fill", &cr, &cg, &cb) &&
       cr == 0 && cg == 255 && cb == 0,
       "SMIL override beats inline style fill");
    OK(anim_f(vm, disc, "x") > -0.01f && anim_f(vm, disc, "x") < 0.01f,
       "discrete from/to holds start value");
    OK(anim_f(vm, lenpx, "x") > 12.49f && anim_f(vm, lenpx, "x") < 12.51f,
       "px length animation interpolates");
    rect_is(vm, geom_rect(vm, lenpct,
                          "org/w3c/dom/svg/SVGLocatableElement", "getBBox"),
            12.5f, 0, 10, 10, "percent length animation interpolates");
    OK(anim_mat(vm, tf, 4) > 14.99f && anim_mat(vm, tf, 4) < 15.01f &&
       anim_mat(vm, tf, 5) > 7.49f && anim_mat(vm, tf, 5) < 7.51f,
       "transform from/by with trailing type whitespace interpolates");
    OK(anim_f(vm, trim, "x") > -0.01f && anim_f(vm, trim, "x") < 0.01f,
       "trailing whitespace calcMode is still discrete");

    a[0].f = 1.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, dyn, "x") > 4.99f && anim_f(vm, dyn, "x") < 5.01f,
       "dynamic animation target starts interpolating");
    an = NULL;
    call_ref(vm, dyn, "org/w3c/dom/svg/SVGElement", "getFirstElementChild",
             "()Lorg/w3c/dom/Element;", NULL, &an);
    OK(an != NULL, "dynamic animation node found");
    if (an) {
        a[0].r = an;
        call_ref(vm, dyn, "org/w3c/dom/Node", "removeChild",
                 "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
        OK(anim_f(vm, dyn, "x") > 0.99f && anim_f(vm, dyn, "x") < 1.01f,
           "removing animation element restores underlying value");
        a[0].r = an;
        call_ref(vm, dyn, "org/w3c/dom/Node", "appendChild",
                 "(Lorg/w3c/dom/Node;)Lorg/w3c/dom/Node;", a, NULL);
        OK(anim_f(vm, dyn, "x") > 4.99f && anim_f(vm, dyn, "x") < 5.01f,
           "re-appending animation element re-enables it");
    }

    a[0].f = 3.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, trim, "x") > 9.99f && anim_f(vm, trim, "x") < 10.01f,
       "trailing whitespace fill value still freezes");
    OK(anim_f(vm, disc, "x") > 9.99f && anim_f(vm, disc, "x") < 10.01f,
       "discrete animation freezes at end");

    a[0].f = 10.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a, NULL);
    OK(anim_f(vm, many, "x") > 9.99f && anim_f(vm, many, "x") < 10.01f,
       "values list with more than 16 entries interpolates");
    nj_root_release(vm, mark);
}

static void test_m2g_animator_timer(nj_vm *vm, nj_port *port)
{
    nj_value args[2], ret;
    nj_ref img = NULL, anim = NULL, doc = NULL, root = NULL;
    nj_u4 mark = nj_root_mark(vm);
    float t = 0.0f;
    int i, advanced = 0;
    int was_running = vm->running;
    nj_status st;

    args[0].r = NULL;
    args[1].r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGImage",
                        "createEmptyImage",
                        "(Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/SVGImage;",
                        args, &ret);
    OK(st == NJ_OK && ret.r != NULL, "timer fixture empty image");
    if (st != NJ_OK || !ret.r) { nj_root_release(vm, mark); return; }
    img = nj_root(vm, ret.r);
    args[0].r = img;
    args[1].r = NULL;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGAnimator",
                        "createAnimator",
                        "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
                        args, &ret);
    OK(st == NJ_OK && ret.r != NULL, "timer fixture animator");
    if (st != NJ_OK || !ret.r) { nj_root_release(vm, mark); return; }
    anim = nj_root(vm, ret.r);
    doc = get_doc(vm, img);
    root = doc ? get_root(vm, doc) : NULL;
    OK(root != NULL, "timer fixture document root");
    if (root) root = nj_root(vm, root);

    vm->running = 1;
    args[0].f = 0.01f;
    st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                 "setTimeIncrement", "(F)V", args, NULL);
    OK(st == NJ_OK, "timer fixture time increment accepted");
    st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                 "play", "()V", NULL, NULL);
    OK(st == NJ_OK, "timer fixture play starts");
    for (i = 0; root && i < 500; i++) {
        if (nj_scheduler_step(vm) != NJ_OK) break;
        if (port && port->sleep_ms) port->sleep_ms(port->ud, 1);
        st = call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                      "getCurrentTime", "()F", NULL, &ret);
        if (st == NJ_OK && ret.f > 0.0f) { advanced = 1; break; }
    }
    OK(advanced, "animator timer advances SVG document time");
    st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                 "pause", "()V", NULL, NULL);
    OK(st == NJ_OK, "timer fixture pause");
    if (root) {
        st = call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                      "getCurrentTime", "()F", NULL, &ret);
        if (st == NJ_OK) t = ret.f;
    }
    for (i = 0; i < 20; i++) {
        (void)nj_scheduler_step(vm);
        if (port && port->sleep_ms) port->sleep_ms(port->ud, 1);
    }
    if (root) {
        st = call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement",
                      "getCurrentTime", "()F", NULL, &ret);
        OK(st == NJ_OK && ret.f == t, "pause stops animator timer");
    }
    st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                 "stop", "()V", NULL, NULL);
    OK(st == NJ_OK, "timer fixture stop");
    vm->running = was_running;
    nj_root_release(vm, mark);
}

static void test_m2g_animator_repaint(nj_vm *vm, nj_port *port)
{
    static const char *paint_xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<rect x=\"0\" y=\"0\" width=\"5\" height=\"5\" fill=\"#ff0000\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" dur=\"2s\"/>"
        "</rect></svg>";
    static const nj_builtin_method rm[] = {
        {"run", "()V", NJ_ACC_PUBLIC}
    };
    static const nj_builtin_class rclass = {
        "test/M2GRunner", "java/lang/Object", NJ_ACC_PUBLIC, NULL, 0,
        rm, 1
    };
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img = NULL, anim = NULL, canvas = NULL, lcimg = NULL, gfx = NULL;
    nj_ref runner = NULL;
    nj_value a[5], ret;
    nj_status st;
    int i;
    int was_running = vm->running;
    nj_class *rkc;

    img = new_svg_image(vm, paint_xml);
    OK(img != NULL, "animator repaint fixture parses");
    if (!img) { nj_root_release(vm, mark); return; }
    img = nj_root(vm, img);
    a[0].r = img; a[1].r = NULL;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGAnimator",
                        "createAnimator",
                        "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
                        a, &ret);
    OK(st == NJ_OK && ret.r != NULL, "animator repaint fixture animator");
    if (st != NJ_OK || !ret.r) { nj_root_release(vm, mark); return; }
    anim = nj_root(vm, ret.r);
    st = call_ref(vm, anim, "javax/microedition/m2g/SVGAnimator",
                  "getTargetComponent", "()Ljava/lang/Object;", NULL, &canvas);
    OK(st == NJ_OK && canvas != NULL, "animator repaint fixture canvas");
    if (st != NJ_OK || !canvas) { nj_root_release(vm, mark); return; }
    canvas = nj_root(vm, canvas);

    /* Canvas paints must clear stale pixels before drawing the next frame. */
    a[0].i = 20; a[1].i = 20;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                        "(II)Ljavax/microedition/lcdui/Image;", a, &ret);
    OK(st == NJ_OK && ret.r != NULL, "animator repaint fixture LCDUI Image");
    if (st == NJ_OK && ret.r) lcimg = nj_root(vm, ret.r);
    if (lcimg) {
        st = call_ref(vm, lcimg, "javax/microedition/lcdui/Image",
                      "getGraphics", "()" D_GRFX, NULL, &gfx);
        OK(st == NJ_OK && gfx != NULL, "animator repaint fixture Graphics");
    }
    if (lcimg && gfx) {
        nj_u4 *px;
        a[0].r = gfx;
        st = nj_call(vm, canvas, "javax/microedition/lcdui/Canvas", "paint",
                     "(Ljavax/microedition/lcdui/Graphics;)V", a, NULL);
        OK(st == NJ_OK, "M2G Canvas.paint at t=0 succeeds");
        px = nj_midp_image_pixels(vm, lcimg);
        OK(px != NULL && (px[2 * 20 + 2] & 0xffffffu) == 0xff0000u,
           "M2G Canvas.paint draws initial animation frame");
        a[0].f = 1.0f;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "incrementTime", "(F)V", a, NULL);
        OK(st == NJ_OK, "SVGImage.incrementTime(1) succeeds");
        a[0].r = gfx;
        st = nj_call(vm, canvas, "javax/microedition/lcdui/Canvas", "paint",
                     "(Ljavax/microedition/lcdui/Graphics;)V", a, NULL);
        OK(st == NJ_OK, "M2G Canvas.paint at t=1 succeeds");
        px = nj_midp_image_pixels(vm, lcimg);
        OK(px != NULL && (px[2 * 20 + 2] & 0xffffffu) == 0xffffffu,
           "M2G Canvas.paint clears the previous frame");
        OK(px != NULL && (px[2 * 20 + 7] & 0xffffffu) == 0xff0000u,
           "M2G Canvas.paint draws the animated rect at its new x");
    }
    nj_root_release(vm, mark);

    /* A paused animator must render SVGImage updates and queue invokeLater. */
    mark = nj_root_mark(vm);
    img = new_svg_image(vm, paint_xml);
    if (!img) { nj_root_release(vm, mark); return; }
    img = nj_root(vm, img);
    a[0].r = img; a[1].r = NULL; ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGAnimator",
                        "createAnimator",
                        "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
                        a, &ret);
    if (st == NJ_OK && ret.r) anim = nj_root(vm, ret.r);
    OK(st == NJ_OK && anim != NULL, "paused fixture animator");
    if (anim) {
        canvas = NULL;
        (void)call_ref(vm, anim, "javax/microedition/m2g/SVGAnimator",
                       "getTargetComponent", "()Ljava/lang/Object;", NULL,
                       &canvas);
        OK(canvas != NULL, "paused fixture canvas");
    }
    if (anim && canvas) {
        canvas = nj_root(vm, canvas);
        st = nj_midp_set_current(vm, canvas);
        OK(st == NJ_OK, "paused fixture makes Canvas current");
        vm->repaint_pending = 0;
        vm->running = 1;
        st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                     "play", "()V", NULL, NULL);
        OK(st == NJ_OK, "paused fixture play");
        st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                     "pause", "()V", NULL, NULL);
        OK(st == NJ_OK, "paused fixture pause");
        vm->repaint_pending = 0;
        a[0].f = 0.25f;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "incrementTime", "(F)V", a, NULL);
        OK(st == NJ_OK, "paused SVGImage.incrementTime succeeds");
        OK(vm->repaint_pending != 0,
           "paused SVGImage update requests Canvas repaint");
        vm->repaint_pending = 0;
        rkc = nj_class_create_builtin(vm, &rclass);
        OK(rkc != NULL, "test Runnable class created");
        if (rkc) rkc->methods[0].native = test_runner_run;
        runner = rkc ? nj_object_new(vm, rclass.name) : NULL;
        OK(runner != NULL, "test Runnable instance created");
        if (runner) {
            runner = nj_root(vm, runner);
            g_runner_calls = 0;
            a[0].r = runner;
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "invokeLater", "(Ljava/lang/Runnable;)V", a, NULL);
            OK(st == NJ_OK, "paused animator invokeLater accepted");
            OK(g_runner_calls == 0,
               "paused animator invokeLater does not run immediately");
            for (i = 0; i < 500 && g_runner_calls == 0; i++) {
                (void)nj_scheduler_step(vm);
                if (port && port->sleep_ms) port->sleep_ms(port->ud, 1);
            }
            OK(g_runner_calls == 1,
               "paused animator timer drains queued Runnable");
        }
        (void)nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                      "stop", "()V", NULL, NULL);
    }
    vm->running = was_running;
    nj_root_release(vm, mark);
}

static void test_m2g_anim_instances(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<rect id=\"a\" x=\"5\" width=\"1\" height=\"1\">"
        "<animate id=\"aa\" attributeName=\"x\" from=\"10\" to=\"20\" dur=\"20s\"/>"
        "</rect>"
        "<rect id=\"b\" x=\"5\" width=\"1\" height=\"1\">"
        "<animate id=\"ab\" attributeName=\"x\" from=\"10\" to=\"30\" dur=\"20s\"/>"
        "</rect>"
        "</svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref doc, root, a, b, aa, ab;
    nj_value a1[1];
    nj_status st;

    OK(img != NULL, "animation instance-time fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    a = doc_by_id(vm, doc, "a");
    b = doc_by_id(vm, doc, "b");
    aa = doc_by_id(vm, doc, "aa");
    ab = doc_by_id(vm, doc, "ab");
    OK(root && a && b && aa && ab, "animation instance-time elements found");
    if (!root || !a || !b || !aa || !ab) return;

    a1[0].f = 0.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    a1[0].f = 2.0f;
    st = call_val(vm, aa, "org/w3c/dom/svg/SVGAnimationElement",
                  "endElementAt", "(F)V", a1, NULL);
    OK(st == NJ_OK, "first endElementAt accepted");
    a1[0].f = 3.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    a1[0].f = 0.0f;
    st = call_val(vm, aa, "org/w3c/dom/svg/SVGAnimationElement",
                  "endElementAt", "(F)V", a1, NULL);
    OK(st == NJ_OK, "second endElementAt accepted");
    a1[0].f = 2.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    OK(anim_f(vm, a, "x") > 4.99f && anim_f(vm, a, "x") < 5.01f,
       "earliest end instance ends the animation");

    a1[0].f = 0.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    st = call_val(vm, aa, "org/w3c/dom/svg/SVGAnimationElement",
                  "beginElementAt", "(F)V", a1, NULL);
    OK(st == NJ_OK, "beginElementAt after end instances accepted");
    a1[0].f = 2.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    OK(anim_f(vm, a, "x") > 4.99f && anim_f(vm, a, "x") < 5.01f,
       "beginElementAt keeps existing end instances");

    a1[0].f = 0.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    call_val(vm, ab, "org/w3c/dom/svg/SVGAnimationElement",
             "beginElementAt", "(F)V", a1, NULL);
    a1[0].f = 5.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    call_val(vm, ab, "org/w3c/dom/svg/SVGAnimationElement",
             "beginElementAt", "(F)V", a1, NULL);
    a1[0].f = 1.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", a1, NULL);
    OK(anim_f(vm, b, "x") > 10.99f && anim_f(vm, b, "x") < 11.01f,
       "earlier begin instance remains in the begin instance list");
}

static void test_m2g_anim_timing_lists(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"20\">"
        "<rect id=\"a\" fill=\"#0000ff\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"fill\" begin=\"0s;2s\" dur=\"1s\" "
        "fill=\"remove\" from=\"#ff0000\" to=\"#00ff00\"/>"
        "</rect>"
        "<rect id=\"b\" fill=\"#0000ff\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"fill\" begin=\"2s;0s\" dur=\"1s\" "
        "fill=\"remove\" from=\"#ff0000\" to=\"#00ff00\"/>"
        "</rect>"
        "<rect id=\"c\" fill=\"#0000ff\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"fill\" begin=\"0s\" dur=\"10s\" "
        "end=\"5s;1s\" fill=\"remove\" from=\"#ff0000\" to=\"#00ff00\"/>"
        "</rect>"
        "<rect id=\"d\" x=\"7\" y=\"0\" width=\"1\" height=\"1\">"
        "<animate attributeName=\"x\" from=\"0\" to=\"10\" dur=\"10s\" "
        "begin=\"3s\" end=\"1s\" fill=\"freeze\"/>"
        "</rect>"
        "</svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref doc, root, a, b, c, d;
    nj_value t[1];
    int r, g, bl;

    OK(img != NULL, "timing-list fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    root = get_root(vm, doc);
    a = doc_by_id(vm, doc, "a");
    b = doc_by_id(vm, doc, "b");
    c = doc_by_id(vm, doc, "c");
    d = doc_by_id(vm, doc, "d");
    OK(root && a && b && c && d, "timing-list elements found");
    if (!root || !a || !b || !c || !d) return;

    t[0].f = 0.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", t, NULL);
    r = g = bl = -1;
    OK(anim_rgb(vm, a, "fill", &r, &g, &bl) &&
       !(r == 0 && g == 0 && bl == 255),
       "first begin instance is active (0s;2s)");
    r = g = bl = -1;
    OK(anim_rgb(vm, b, "fill", &r, &g, &bl) &&
       !(r == 0 && g == 0 && bl == 255),
       "earlier extra begin instance is active (2s;0s)");
    r = g = bl = -1;
    OK(anim_rgb(vm, c, "fill", &r, &g, &bl) &&
       !(r == 0 && g == 0 && bl == 255),
       "animation with an end list is active before its earliest end");

    t[0].f = 1.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", t, NULL);
    r = g = bl = -1;
    OK(anim_rgb(vm, a, "fill", &r, &g, &bl) &&
       r == 0 && g == 0 && bl == 255,
       "first begin instance with fill=remove expires");
    r = g = bl = -1;
    OK(anim_rgb(vm, b, "fill", &r, &g, &bl) &&
       r == 0 && g == 0 && bl == 255,
       "earlier extra begin instance expires");
    r = g = bl = -1;
    OK(anim_rgb(vm, c, "fill", &r, &g, &bl) &&
       r == 0 && g == 0 && bl == 255,
       "earliest end in the end list terminates the animation");

    t[0].f = 2.5f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", t, NULL);
    r = g = bl = -1;
    OK(anim_rgb(vm, a, "fill", &r, &g, &bl) &&
       !(r == 0 && g == 0 && bl == 255),
       "later begin instance in the list starts the animation again");
    r = g = bl = -1;
    OK(anim_rgb(vm, b, "fill", &r, &g, &bl) &&
       !(r == 0 && g == 0 && bl == 255),
       "second begin in the reordered list starts at 2s");
    OK(anim_f(vm, d, "x") > 6.99f && anim_f(vm, d, "x") < 7.01f,
       "end before begin leaves the animation inactive");

    t[0].f = 4.0f;
    call_val(vm, root, "org/w3c/dom/svg/SVGSVGElement", "setCurrentTime",
             "(F)V", t, NULL);
    OK(anim_f(vm, d, "x") > 6.99f && anim_f(vm, d, "x") < 7.01f,
       "end before begin stays inactive past its begin");
}


static void test_m2g_inline_style(nj_vm *vm)
{
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\">"
        "<rect id=\"box\" x=\"0\" y=\"0\" width=\"10\" height=\"10\" "
        "fill=\"blue\" style=\"fill:red;stroke:#00ff00;stroke-width:4;"
        "fill-rule:evenodd;font-size:6px\"/>"
        "<g id=\"grp\" fill=\"red\" style=\"fill:blue;font-size:10\">"
        "<text id=\"txt\">hi</text>"
        "</g></svg>";
    nj_ref img = new_svg_image(vm, xml);
    nj_ref doc, box, grp, txt;
    nj_value a[3], ret;
    nj_status st;

    OK(img != NULL, "inline style fixture parses");
    if (!img) return;
    doc = get_doc(vm, img);
    box = doc_by_id(vm, doc, "box");
    grp = doc_by_id(vm, doc, "grp");
    txt = doc_by_id(vm, doc, "txt");
    OK(doc && box && grp && txt, "inline style elements found");

    a[0].r = nj_string_new(vm, "fill-rule");
    ret.r = NULL;
    st = call_ref(vm, box, "org/w3c/dom/svg/SVGElement", "getTrait",
                  "(Ljava/lang/String;)Ljava/lang/String;", a, &ret.r);
    OK(st == NJ_OK && str_is(ret.r, "evenodd"),
       "style fill-rule is returned by getTrait");

    a[0].r = nj_string_new(vm, "fill");
    ret.r = NULL;
    st = call_ref(vm, box, "org/w3c/dom/svg/SVGElement", "getRGBColorTrait",
                  "(Ljava/lang/String;)" D_SVGRGB, a, &ret.r);
    OK(st == NJ_OK && ret.r != NULL, "style fill returns RGB color");
    if (ret.r) {
        nj_ref col = ret.r;
        ret.i = -1;
        call_val(vm, col, "org/w3c/dom/svg/SVGRGBColor", "getRed", "()I",
                 NULL, &ret);
        OK(ret.i == 255, "style fill red channel is 255");
        ret.i = -1;
        call_val(vm, col, "org/w3c/dom/svg/SVGRGBColor", "getGreen", "()I",
                 NULL, &ret);
        OK(ret.i == 0, "style fill green channel is 0");
    }

    a[0].r = nj_string_new(vm, "stroke-width");
    ret.f = -1.0f;
    st = call_val(vm, box, "org/w3c/dom/svg/SVGElement", "getFloatTrait",
                  "(Ljava/lang/String;)F", a, &ret);
    OK(st == NJ_OK && ret.f == 4.0f, "style stroke-width getter returns 4");

    a[0].r = nj_string_new(vm, "font-size");
    ret.f = -1.0f;
    st = call_val(vm, txt, "org/w3c/dom/svg/SVGElement", "getFloatTrait",
                  "(Ljava/lang/String;)F", a, &ret);
    OK(st == NJ_OK && ret.f == 10.0f,
       "style font-size inherits from parent group");

    a[0].r = nj_string_new(vm, "fill");
    ret.r = NULL;
    st = call_ref(vm, txt, "org/w3c/dom/svg/SVGElement", "getRGBColorTrait",
                  "(Ljava/lang/String;)" D_SVGRGB, a, &ret.r);
    OK(st == NJ_OK && ret.r != NULL, "style fill inherits from parent group");
    if (ret.r) {
        nj_ref col = ret.r;
        ret.i = -1;
        call_val(vm, col, "org/w3c/dom/svg/SVGRGBColor", "getBlue", "()I",
                 NULL, &ret);
        OK(ret.i == 255,
           "style fill overrides presentation attribute on parent");
    }

    a[0].r = nj_string_new(vm, "fill-rule");
    a[1].r = nj_string_new(vm, "nonzero");
    st = call_ref(vm, box, "org/w3c/dom/svg/SVGElement", "setTrait",
                  "(Ljava/lang/String;Ljava/lang/String;)V", a, NULL);
    OK(st == NJ_OK, "setTrait updates fill-rule presentation attribute");
    ret.r = NULL;
    st = call_ref(vm, box, "org/w3c/dom/svg/SVGElement", "getTrait",
                  "(Ljava/lang/String;)Ljava/lang/String;", a, &ret.r);
    OK(st == NJ_OK && str_is(ret.r, "evenodd"),
       "style fill-rule still wins over presentation attribute");
}

static void test_m2g_file_loader(nj_vm *vm)
{
    const char *path = "m2g_tmp_large_bad.svg";
    FILE *fp;
    nj_u4 mark, first, second;
    nj_value args[2], ret;
    int i;
    nj_status st;

    fp = fopen(path, "wb");
    OK(fp != NULL, "create temporary large SVG file");
    if (!fp) return;
    fputs("<svg xmlns=\"http://www.w3.org/2000/svg\">", fp);
    for (i = 0; i < 12000; i++) fputc('x', fp);
    fputs("</svg>", fp);
    fclose(fp);

    mark = nj_root_mark(vm);
    args[0].r = nj_root(vm, nj_string_new(vm, path));
    args[1].r = NULL;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGImage", "createImage",
                        "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
                        args, &ret);
    OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
       "malformed large SVG file raises IOException");
    nj_clear_exception(vm);
    first = nj_host_live_count(vm);
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGImage", "createImage",
                        "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
                        args, &ret);
    OK(st != NJ_OK && has_exc(vm, "java/io/IOException"),
       "repeated malformed SVG file still raises IOException");
    nj_clear_exception(vm);
    second = nj_host_live_count(vm);
    OK(first == second, "large SVG file loader does not leak host blocks");
    nj_root_release(vm, mark);
    remove(path);

    mark = nj_root_mark(vm);
    args[0].r = nj_root(vm, nj_string_new(vm, "ftp://example.invalid/image.svg"));
    args[1].r = NULL;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGImage", "createImage",
                        "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
                        args, &ret);
    OK(st != NJ_OK && has_exc(vm, "java/lang/IllegalArgumentException"),
       "unsupported createImage URL scheme raises IllegalArgumentException");
    nj_clear_exception(vm);
    nj_root_release(vm, mark);
}

static void test_m2g_url_trait_resolve(nj_vm *vm, nj_port *port)
{
    const char *path = "/tmp/nj2me_m2g_ns.svg";
    const char *url = "file:///root/tmp/nj2me_m2g_ns.svg";
    const char *xlink = "http://www.w3.org/1999/xlink";
    const char *old_fs = port ? port->fs_dir : NULL;
    FILE *fp = fopen(path, "wb");
    nj_u4 mark;
    nj_value args[2];
    nj_ref img = NULL, doc, el, got, ns = NULL, name = NULL;
    nj_status st;

    OK(fp != NULL, "create base SVG file for URI trait test");
    if (!fp) return;
    fputs("<svg xmlns=\"http://www.w3.org/2000/svg\" "
          "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"10\" "
          "height=\"10\">"
          "<image id=\"im\" xlink:href=\"pics/a.png\" width=\"1\" height=\"1\"/>"
          "<image id=\"im2\" xlink:href=\"pics/../up/./a.png\" width=\"1\" height=\"1\"/>"
          "<image id=\"im3\" xlink:href=\"../sib/./a.png\" width=\"1\" height=\"1\"/>"
          "<image id=\"im4\" xlink:href=\"?v=1\" width=\"1\" height=\"1\"/>"
          "<use id=\"u\" xlink:href=\"#im\"/></svg>", fp);
    fclose(fp);
    if (port) port->fs_dir = "/";

    mark = nj_root_mark(vm);
    args[0].r = nj_root(vm, nj_string_new(vm, url));
    args[1].r = NULL;
    st = call_static_ref(vm, "javax/microedition/m2g/ScalableImage", "createImage",
                         "(Ljava/lang/String;Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/ScalableImage;",
                         args, &img);
    OK(st == NJ_OK && img != NULL, "SVG image loads from file URL");
    if (img) {
        doc = get_doc(vm, img);
        el = doc ? doc_by_id(vm, doc, "im") : NULL;
        OK(el != NULL, "file URL image element found");
        ns = nj_root(vm, nj_string_new(vm, xlink));
        name = nj_root(vm, nj_string_new(vm, "href"));
        if (el) {
            args[0].r = ns;
            args[1].r = name;
            got = NULL;
            st = call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                          "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                          args, &got);
            OK(st == NJ_OK && str_is(got, "file:///root/tmp/pics/a.png"),
               "getTraitNS resolves relative xlink:href to absolute URI");
        }
        el = doc ? doc_by_id(vm, doc, "im2") : NULL;
        OK(el != NULL, "file URL nested-href image element found");
        if (el) {
            args[0].r = ns;
            args[1].r = name;
            got = NULL;
            st = call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                          "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                          args, &got);
            OK(st == NJ_OK && str_is(got, "file:///root/tmp/up/a.png"),
               "getTraitNS collapses dot segments in resolved URI");
        }
        el = doc ? doc_by_id(vm, doc, "im3") : NULL;
        OK(el != NULL, "file URL parent-relative image element found");
        if (el) {
            args[0].r = ns;
            args[1].r = name;
            got = NULL;
            st = call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                          "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                          args, &got);
            OK(st == NJ_OK && str_is(got, "file:///root/sib/a.png"),
               "getTraitNS collapses parent-relative URI segments");
        }
        el = doc ? doc_by_id(vm, doc, "im4") : NULL;
        OK(el != NULL, "file URL query-only href image element found");
        if (el) {
            args[0].r = ns;
            args[1].r = name;
            got = NULL;
            st = call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                          "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                          args, &got);
            OK(st == NJ_OK &&
               str_is(got, "file:///root/tmp/nj2me_m2g_ns.svg?v=1"),
               "getTraitNS keeps the base path for a query-only href");
        }
        el = doc ? doc_by_id(vm, doc, "u") : NULL;
        OK(el != NULL, "file URL use element found");
        if (el) {
            args[0].r = ns;
            args[1].r = name;
            got = NULL;
            st = call_ref(vm, el, "org/w3c/dom/svg/SVGElement", "getTraitNS",
                          "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                          args, &got);
            OK(st == NJ_OK &&
               str_is(got, "file:///root/tmp/nj2me_m2g_ns.svg#im"),
               "getTraitNS resolves local xlink:href against base document");
        }
    }
    if (!img) clear_exc(vm);
    if (port) port->fs_dir = old_fs;
    remove(path);
    nj_root_release(vm, mark);
}

static void test_m2g_connector_streams(nj_vm *vm, nj_port *port)
{
    static const unsigned char inbytes[8] = {
        0x41, 0x42, 0x43, 0x44, 0x12, 0x34, 0x56, 0x78
    };
    const char *inpath = "/tmp/nj2me_conn_in.txt";
    const char *outpath = "/tmp/nj2me_conn_out.txt";
    const char *old_fs = port ? port->fs_dir : NULL;
    nj_u4 mark;
    nj_value a[2], r;
    nj_ref s;
    nj_status st;
    FILE *fp;
    unsigned char buf[8];

    fp = fopen(inpath, "wb");
    OK(fp != NULL, "create Connector stream input fixture");
    if (!fp) return;
    fwrite(inbytes, 1u, sizeof(inbytes), fp);
    fclose(fp);
    remove(outpath);
    if (port) port->fs_dir = "/";

    mark = nj_root_mark(vm);
    a[0].r = nj_root(vm, nj_string_new(vm,
                      "file:///root/tmp/nj2me_conn_in.txt"));
    s = NULL;
    st = call_static_ref(vm, "javax/microedition/io/Connector",
                         "openInputStream",
                         "(Ljava/lang/String;)Ljava/io/InputStream;",
                         a, &s);
    OK(st == NJ_OK && s != NULL,
       "Connector.openInputStream returns an InputStream");
    if (s) {
        r.i = -1;
        call_val(vm, s, "java/io/InputStream", "read", "()I", NULL, &r);
        OK(r.i == 0x41, "Connector.openInputStream reads file bytes");
        call_ref(vm, s, "java/io/InputStream", "close", "()V", NULL, NULL);
    }
    nj_root_release(vm, mark);
    if (s) clear_exc(vm);

    mark = nj_root_mark(vm);
    a[0].r = nj_root(vm, nj_string_new(vm,
                      "file:///root/tmp/nj2me_conn_in.txt"));
    s = NULL;
    st = call_static_ref(vm, "javax/microedition/io/Connector",
                         "openDataInputStream",
                         "(Ljava/lang/String;)Ljava/io/DataInputStream;",
                         a, &s);
    OK(st == NJ_OK && s != NULL,
       "Connector.openDataInputStream returns a DataInputStream");
    if (s) {
        r.i = 0;
        call_val(vm, s, "java/io/DataInputStream", "readInt", "()I",
                 NULL, &r);
        OK(r.i == 0x41424344,
           "Connector.openDataInputStream wraps the connection stream");
        call_ref(vm, s, "java/io/DataInputStream", "close", "()V",
                 NULL, NULL);
    }
    nj_root_release(vm, mark);
    clear_exc(vm);

    fp = fopen(outpath, "wb");
    if (fp) fclose(fp);
    mark = nj_root_mark(vm);
    a[0].r = nj_root(vm, nj_string_new(vm,
                      "file:///root/tmp/nj2me_conn_out.txt"));
    a[1].i = 0;
    s = NULL;
    st = call_static_ref(vm, "javax/microedition/io/Connector",
                         "openOutputStream",
                         "(Ljava/lang/String;)Ljava/io/OutputStream;",
                         a, &s);
    OK(st == NJ_OK && s != NULL,
       "Connector.openOutputStream returns an OutputStream");
    if (s) {
        a[0].i = 'Z';
        call_ref(vm, s, "java/io/OutputStream", "write", "(I)V",
                 a, NULL);
        call_ref(vm, s, "java/io/OutputStream", "close", "()V",
                 NULL, NULL);
    }
    nj_root_release(vm, mark);
    clear_exc(vm);
    fp = fopen(outpath, "rb");
    OK(fp != NULL && fread(buf, 1u, 1u, fp) == 1u && buf[0] == 'Z',
       "Connector.openOutputStream writes file bytes");
    if (fp) fclose(fp);
    remove(outpath);

    fp = fopen(outpath, "wb");
    if (fp) fclose(fp);
    mark = nj_root_mark(vm);
    a[0].r = nj_root(vm, nj_string_new(vm,
                      "file:///root/tmp/nj2me_conn_out.txt"));
    a[1].i = 0;
    s = NULL;
    st = call_static_ref(vm, "javax/microedition/io/Connector",
                         "openDataOutputStream",
                         "(Ljava/lang/String;)Ljava/io/DataOutputStream;",
                         a, &s);
    OK(st == NJ_OK && s != NULL,
       "Connector.openDataOutputStream returns a DataOutputStream");
    if (s) {
        a[0].i = 0x12345678;
        call_ref(vm, s, "java/io/DataOutputStream", "writeInt", "(I)V",
                 a, NULL);
        call_ref(vm, s, "java/io/DataOutputStream", "close", "()V",
                 NULL, NULL);
    }
    nj_root_release(vm, mark);
    clear_exc(vm);
    fp = fopen(outpath, "rb");
    OK(fp != NULL && fread(buf, 1u, 4u, fp) == 4u &&
       buf[0] == 0x12 && buf[1] == 0x34 &&
       buf[2] == 0x56 && buf[3] == 0x78,
       "Connector.openDataOutputStream wraps the output stream");
    if (fp) fclose(fp);

    if (port) port->fs_dir = old_fs;
    remove(inpath);
    remove(outpath);
}

static void test_m2g_xml_markup(nj_vm *vm)
{
    static const char *valid =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
        "<rect id=\"r&amp;s&#38;t\" x=\"0\" y=\"0\" width=\"10\" height=\"10\"/>"
        "<text x=\"2\" y=\"20\" font-size=\"14\" fill=\"#000000\">"
        "<![CDATA[A&B < C]]></text></svg>";
    static const char *named =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
        "<text x=\"2\" y=\"20\" font-size=\"14\" fill=\"#000000\">A&amp;B</text>"
        "</svg>";
    static const char *numeric =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\">"
        "<text x=\"2\" y=\"20\" font-size=\"14\" fill=\"#000000\">A&#38;B</text>"
        "</svg>";
    nj_u4 mark = nj_root_mark(vm);
    nj_ref img, doc, rect;
    nj_ref named_img = NULL, named_lc = NULL;
    nj_ref numeric_img = NULL, numeric_lc = NULL;
    int ok_named, ok_numeric;

    img = new_svg_image(vm, valid);
    OK(img != NULL, "valid XML entities and CDATA parse");
    doc = img ? get_doc(vm, img) : NULL;
    rect = doc ? doc_by_id(vm, doc, "r&s&t") : NULL;
    OK(rect != NULL, "named and numeric entities decode in attributes");

    ok_named = render_small_svg(vm, named, 40, &named_img, &named_lc);
    ok_numeric = render_small_svg(vm, numeric, 40, &numeric_img, &numeric_lc);
    OK(ok_named && ok_numeric, "entity-encoded text renders");
    if (ok_named && ok_numeric) {
        nj_u4 *pn = nj_midp_image_pixels(vm, named_lc);
        nj_u4 *pd = nj_midp_image_pixels(vm, numeric_lc);
        int i, ink = 0, same = (pn != NULL && pd != NULL);
        if (pn && pd) {
            for (i = 0; i < 40 * 40; i++) {
                if (pn[i] != pn[0]) ink++;
                if (pn[i] != pd[i]) same = 0;
            }
        }
        OK(ink > 0, "entity-encoded text produces glyphs");
        OK(same, "named and numeric text entities render identically");
    }

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><text>&bogus;</text></svg>");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "unknown entity in text raises IOException");
    nj_clear_exception(vm);

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><text>A&B</text></svg>");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "bare ampersand in text raises IOException");
    nj_clear_exception(vm);

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\">"
        "<rect id=\"a&bogus;\" width=\"1\" height=\"1\"/></svg>");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "unknown entity in attribute raises IOException");
    nj_clear_exception(vm);

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\">"
        "<rect id=\"a<b\" width=\"1\" height=\"1\"/></svg>");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "unescaped '<' in attribute raises IOException");
    nj_clear_exception(vm);

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><text>]]></text></svg>");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "']]>' in character data raises IOException");
    nj_clear_exception(vm);

    nj_root_release(vm, mark);
}

static void test_m2g_dom_validation(nj_vm *vm)
{
    static const char *const bad[] = {
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><circle/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><path/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><image/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\">"
        "<image xlink:href=\"#foo\" width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect width=\"bogus\" "
        "height=\"10\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect width=\"-5\" "
        "height=\"10\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"bogus\">"
        "<rect width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect width=\"1\" "
        "height=\"1\" fill=\"notacolor\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\">"
        "<text font-weight=\"150\">x</text></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"/><!--",
        "<svg xmlns=\"http://www.w3.org/2000/svg\"/><?pi",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 -1 10\">"
        "<rect width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 10 10 junk\">"
        "<rect width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 10 10,\">"
        "<rect width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "preserveAspectRatio=\"bogus\">"
        "<rect width=\"1\" height=\"1\"/></svg>",
        "<svg xmlns=\"http://www.w3.org/2000/svg\" "
        "preserveAspectRatio=\"xMidYMid bogus\">"
        "<rect width=\"1\" height=\"1\"/></svg>"
    };
    static const char *const dup =
        "<svg xmlns=\"http://www.w3.org/2000/svg\">"
        "<rect x=\"1\" x=\"2\" width=\"1\" height=\"1\"/></svg>";
    nj_u4 mark = nj_root_mark(vm);
    nj_u4 before, after;
    nj_ref img;
    int i;

    for (i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        img = new_svg_image(vm, bad[i]);
        OK(img == NULL && has_exc(vm, "java/io/IOException"),
           "invalid SVG document raises IOException");
        clear_exc(vm);
    }

    img = new_svg_image(vm,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0,0,10,10\">"
        "<rect width=\"1\" height=\"1\"/></svg>");
    OK(img != NULL, "comma-separated viewBox is accepted");

    before = nj_host_live_count(vm);
    for (i = 0; i < 100; i++) {
        img = new_svg_image(vm, dup);
        if (img || !has_exc(vm, "java/io/IOException")) break;
        clear_exc(vm);
    }
    after = nj_host_live_count(vm);
    OK(i == 100, "repeated duplicate-attribute XML raises IOException");
    OK(before == after, "malformed element start-tag does not leak host blocks");
    nj_root_release(vm, mark);
}

int main(void)
{
    nj_port port;
    nj_vm *vm;
    nj_class *c;
    nj_ref img, doc, root, node, g, anim, sg, canvas, lcimg, gfx;
    nj_value args[8], ret;
    nj_status st;
    const char *xml =
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20\" height=\"30\" "
        "viewBox=\"0 0 20 30\"><rect id=\"r1\" x=\"1\" y=\"2\" width=\"10\" "
        "height=\"12\" fill=\"#ff0000\"/></svg>";

    setvbuf(stdout, NULL, _IONBF, 0);
    printf("== nano_j2me javax.microedition.m2g test ==\n");
    memset(&port, 0, sizeof(port));
    if (nj_port_headless(&port) != NJ_OK) return 2;
    vm = nj_vm_create(&port, 8u * 1024u * 1024u);
    if (!vm) return 2;

    /* Public classes and the single-super interface chains. */
    c = nj_class_lookup(vm, "javax/microedition/m2g/SVGImage");
    OK(c != NULL, "SVGImage exists");
    OK(c && strcmp(c->super_name, "javax/microedition/m2g/ScalableImage") == 0,
       "SVGImage extends ScalableImage");
    OK(nj_class_lookup(vm, "javax/microedition/m2g/SVGAnimator") != NULL,
       "SVGAnimator exists");
    OK(nj_class_lookup(vm, "javax/microedition/m2g/ScalableGraphics") != NULL,
       "ScalableGraphics exists");
    OK(nj_class_lookup(vm, "javax/microedition/m2g/ExternalResourceHandler") != NULL,
       "ExternalResourceHandler exists");
    OK(nj_class_lookup(vm, "javax/microedition/m2g/SVGEventListener") != NULL,
       "SVGEventListener exists");
    c = nj_class_lookup(vm, "org/w3c/dom/svg/SVGElement");
    OK(c != NULL, "SVGElement exists");
    OK(nj_class_lookup(vm, "org/w3c/dom/Document") != NULL, "Document exists");
    OK(nj_class_lookup(vm, "org/w3c/dom/events/EventTarget") != NULL,
       "EventTarget exists");
    {
        nj_class *et = nj_class_lookup(vm, "org/w3c/dom/events/EventTarget");
        nj_class *svg = nj_class_lookup(vm, "org/w3c/dom/svg/SVGSVGElement");
        nj_class *loc = nj_class_lookup(vm, "org/w3c/dom/svg/SVGLocatableElement");
        OK(et && c && nj_class_is_assignable(c, et),
           "SVGElement implements EventTarget");
        OK(svg && loc && nj_class_is_assignable(svg, loc),
           "SVGSVGElement extends SVGLocatableElement");
    }

    /* Public constants are installed after class linking. */
    {
        nj_field *f = nj_field_lookup(vm, "org/w3c/dom/svg/SVGPath", "MOVE_TO",
                                      "S", 1);
        nj_field *g = nj_field_lookup(vm, "javax/microedition/m2g/ScalableGraphics",
                                      "RENDERING_QUALITY_HIGH", "I", 1);
        OK(f && nj_field_read_int(vm, NULL, f) == 77, "SVGPath.MOVE_TO == 77");
        OK(g && nj_field_read_int(vm, NULL, g) == 2,
           "ScalableGraphics.RENDERING_QUALITY_HIGH == 2");
        f = nj_field_lookup(vm, "org/w3c/dom/DOMException", "INDEX_SIZE_ERR",
                            "S", 1);
        OK(f && nj_field_read_int(vm, NULL, f) == 1,
           "DOMException.INDEX_SIZE_ERR == 1");
    }

    /* Empty SVG image: default 100x100 document with an SVG root. */
    args[0].r = NULL;
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/SVGImage", "createEmptyImage",
                        "(Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/SVGImage;",
                        args, &ret);
    OK(st == NJ_OK && ret.r != NULL, "SVGImage.createEmptyImage succeeds");
    img = ret.r;
    if (img) {
        ret.i = 0;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "getViewportWidth", "()I", NULL, &ret);
        OK(st == NJ_OK && ret.i == 100, "empty image default viewport width 100");
        ret.i = 0;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "getViewportHeight", "()I", NULL, &ret);
        OK(st == NJ_OK && ret.i == 100, "empty image default viewport height 100");
        ret.r = NULL;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "getDocument", "()" D_DOCUMENT, NULL, &ret);
        OK(st == NJ_OK && ret.r != NULL, "getDocument returns a Document");
        doc = ret.r;
        if (doc) {
            args[0].r = nj_string_new(vm, "http://www.w3.org/2000/svg");
            args[1].r = nj_string_new(vm, "rect");
            ret.r = NULL;
            st = nj_call(vm, doc, "org/w3c/dom/Document", "createElementNS",
                         "(Ljava/lang/String;Ljava/lang/String;)Lorg/w3c/dom/Element;",
                         args, &ret);
            OK(st == NJ_OK && ret.r != NULL, "Document.createElementNS(rect) works");
            node = ret.r;
            if (node) {
                args[0].r = nj_string_new(vm, "fill-rule");
                args[1].r = nj_string_new(vm, "evenodd");
                st = nj_call(vm, node, "org/w3c/dom/svg/SVGElement", "setTrait",
                             "(Ljava/lang/String;Ljava/lang/String;)V", args, NULL);
                OK(st == NJ_OK, "setTrait(fill-rule) works");
                ret.r = NULL;
                st = nj_call(vm, node, "org/w3c/dom/svg/SVGElement", "getTrait",
                             "(Ljava/lang/String;)Ljava/lang/String;", args, &ret);
                OK(st == NJ_OK && ret.r &&
                   nj_string_equals_utf8(ret.r, "evenodd"),
                   "getTrait(fill-rule) returns the stored value");
            }
        }
    }

    /* Parse an SVG document through ScalableImage.createImage(InputStream). */
    img = new_svg_image(vm, xml);
    OK(img != NULL, "SVGImage.createImage parses a simple SVG");
    if (img) {
        ret.i = 0;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "getViewportWidth", "()I", NULL, &ret);
        OK(st == NJ_OK && ret.i == 20, "parsed SVG viewport width 20");
        ret.i = 0;
        st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                     "getViewportHeight", "()I", NULL, &ret);
        OK(st == NJ_OK && ret.i == 30, "parsed SVG viewport height 30");
    }

    /* Root viewport dimensions accept CSS units. */
    {
        static const char *unit_root =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"90px\" "
            "height=\"180px\" viewBox=\"0 0 90 180\"><rect width=\"10\" "
            "height=\"10\"/></svg>";
        img = new_svg_image(vm, unit_root);
        OK(img != NULL, "root with px width/height parses");
        if (img) {
            ret.i = 0;
            st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                         "getViewportWidth", "()I", NULL, &ret);
            OK(st == NJ_OK && ret.i == 90, "px root width sets viewport width");
            ret.i = 0;
            st = nj_call(vm, img, "javax/microedition/m2g/SVGImage",
                         "getViewportHeight", "()I", NULL, &ret);
            OK(st == NJ_OK && ret.i == 180, "px root height sets viewport height");
        }
    }

    /* Bad XML must surface as IOException. */
    img = new_svg_image(vm, "<svg><broken");
    OK(img == NULL && has_exc(vm, "java/io/IOException"),
       "malformed SVG raises IOException");
    nj_clear_exception(vm);

    /* Animator and its Canvas component. */
    args[0].r = img /* NULL: previous parse failed */;
    {
        nj_ref empty = NULL;
        nj_value a[1];
        nj_value r2;
        a[0].r = NULL;
        st = nj_call_static(vm, "javax/microedition/m2g/SVGImage",
                            "createEmptyImage",
                            "(Ljavax/microedition/m2g/ExternalResourceHandler;)Ljavax/microedition/m2g/SVGImage;",
                            a, &r2);
        if (st == NJ_OK) empty = r2.r;
        args[0].r = empty;
        args[1].r = NULL;
        ret.r = NULL;
        st = nj_call_static(vm, "javax/microedition/m2g/SVGAnimator",
                            "createAnimator",
                            "(Ljavax/microedition/m2g/SVGImage;)Ljavax/microedition/m2g/SVGAnimator;",
                            args, &ret);
        OK(st == NJ_OK && ret.r != NULL, "SVGAnimator.createAnimator works");
        anim = ret.r;
        if (anim) {
            ret.r = NULL;
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "getTargetComponent", "()Ljava/lang/Object;", NULL, &ret);
            OK(st == NJ_OK && ret.r != NULL, "animator target component exists");
            canvas = ret.r;
            OK(canvas && nj_class_is_assignable(canvas->cls,
                                                nj_class_lookup(vm, "javax/microedition/lcdui/Canvas")),
               "target component is a Canvas");
            ret.f = 0.0f;
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "getTimeIncrement", "()F", NULL, &ret);
            OK(st == NJ_OK && ret.f > 0.09f && ret.f < 0.11f,
               "default time increment is 0.1");
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "play", "()V", NULL, NULL);
            OK(st == NJ_OK, "play from stopped succeeds");
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "play", "()V", NULL, NULL);
            OK(st != NJ_OK && has_exc(vm, "java/lang/IllegalStateException"),
               "play while playing raises IllegalStateException");
            nj_clear_exception(vm);
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "pause", "()V", NULL, NULL);
            OK(st == NJ_OK, "pause from playing succeeds");
            st = nj_call(vm, anim, "javax/microedition/m2g/SVGAnimator",
                         "stop", "()V", NULL, NULL);
            OK(st == NJ_OK, "stop from paused succeeds");
        }
    }

    /* ScalableGraphics validation and drawing through real Graphics. */
    ret.r = NULL;
    st = nj_call_static(vm, "javax/microedition/m2g/ScalableGraphics",
                        "createInstance", "()" D_SGRAPH, NULL, &ret);
    OK(st == NJ_OK && ret.r != NULL, "ScalableGraphics.createInstance works");
    sg = ret.r;
    if (sg) {
        args[0].i = 3;
        st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                     "setRenderingQuality", "(I)V", args, NULL);
        OK(st != NJ_OK && has_exc(vm, "java/lang/IllegalArgumentException"),
           "invalid rendering quality raises IAE");
        nj_clear_exception(vm);
        args[0].i = 1;
        st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                     "setRenderingQuality", "(I)V", args, NULL);
        OK(st == NJ_OK, "RENDERING_QUALITY_LOW accepted");
        args[0].f = 1.5f;
        st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                     "setTransparency", "(F)V", args, NULL);
        OK(st != NJ_OK && has_exc(vm, "java/lang/IllegalArgumentException"),
           "transparency > 1 raises IAE");
        nj_clear_exception(vm);
        args[0].f = 0.5f;
        st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                     "setTransparency", "(F)V", args, NULL);
        OK(st == NJ_OK, "transparency 0.5 accepted");

        args[0].i = 32;
        args[1].i = 32;
        ret.r = NULL;
        st = nj_call_static(vm, "javax/microedition/lcdui/Image", "createImage",
                            "(II)Ljavax/microedition/lcdui/Image;", args, &ret);
        OK(st == NJ_OK && ret.r != NULL, "LCDUI Image.createImage works");
        lcimg = ret.r;
        ret.r = NULL;
        st = nj_call(vm, lcimg, "javax/microedition/lcdui/Image", "getGraphics",
                     "()" D_GRFX, NULL, &ret);
        OK(st == NJ_OK && ret.r != NULL, "Image.getGraphics works");
        gfx = ret.r;
        args[0].r = gfx;
        st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                     "bindTarget", "(Ljava/lang/Object;)V", args, NULL);
        OK(st == NJ_OK, "bindTarget(Graphics) succeeds");

        /* Render the parsed SVG into the real image's Graphics. */
        img = new_svg_image(vm, xml);
        OK(img != NULL, "valid SVG image parses for rendering");
        if (img) {
            args[0].i = 0;
            args[1].i = 0;
            args[2].r = img;
            st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                         "render", "(IILjavax/microedition/m2g/ScalableImage;)V",
                         args, NULL);
            OK(st == NJ_OK, "ScalableGraphics.render completes without error");
            args[0].r = NULL;
            st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                         "releaseTarget", "()V", NULL, NULL);
            OK(st == NJ_OK, "releaseTarget after render succeeds");
            st = nj_call(vm, sg, "javax/microedition/m2g/ScalableGraphics",
                         "releaseTarget", "()V", NULL, NULL);
            OK(st != NJ_OK && has_exc(vm, "java/lang/IllegalStateException"),
               "double releaseTarget raises IllegalStateException");
            nj_clear_exception(vm);
        }
    }

    test_m2g_dom(vm);
    test_m2g_dom_audit(vm);
    test_m2g_geometry(vm);
    test_m2g_geometry_audit(vm);
    test_m2g_viewport_traits(vm);
    test_m2g_resources_events(vm);
    test_m2g_image_render(vm);
    test_m2g_animation(vm);
    test_m2g_smil_regressions(vm);
    test_m2g_smil_audit(vm);
    test_m2g_anim_instances(vm);
    test_m2g_anim_timing_lists(vm);
    test_m2g_inline_style(vm);
    test_m2g_file_loader(vm);
    test_m2g_url_trait_resolve(vm, &port);
    test_m2g_connector_streams(vm, &port);
    test_m2g_fc_policy(vm, &port);
    test_m2g_xml_markup(vm);
    test_m2g_dom_validation(vm);
    test_m2g_animator_timer(vm, &port);
    test_m2g_animator_repaint(vm, &port);
    nj_vm_destroy(vm);
    printf("%d passed, %d failed\n", g_pass, g_fail);
    nj_port_shutdown(&port);
    return g_fail ? 1 : 0;
}
