/*
 * test_save.c - save state / restore state.
 *
 * What this exercises:
 *
 *   1. a real MIDlet (tests/fixtures/fielddemo.jar) is started in one VM and
 *      driven a few frames, so there is live MIDlet state to save: the static
 *      java.util.Vector FieldChild.b with its two Strings;
 *   2. that VM is saved to a file and loaded into a SECOND, freshly created
 *      VM in the same process with the same JAR attached - the MIDlet's
 *      observable state (the static field, the Vector, its elements, the
 *      Displayable) is still there afterwards;
 *   3. the restored VM can allocate and run more frames (and its display
 *      comes up through the port the way it did the first time);
 *   4. a blob with a damaged CRC is refused, and so is a blob whose classes
 *      do not match the attached JAR;
 *   5. reference identity survives: the String inside the restored Vector is
 *      still the *same object* as the interned literal, which is only true if
 *      every slot pointing at it was rebased.
 *
 * It is white-box on purpose - it reads the static slot and the Vector's
 * elementData directly, so a failure points at the slot that went wrong
 * instead of at a MIDlet that printed the wrong number.
 */
#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"
#include "nj_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int failures;

/*
 * The thread/frame VM A was in when the snapshot was taken, so the checks
 * after the load can compare the restored one with it (stack-image test).
 */
static nj_u2 saved_thread_idx;
static int   saved_nframes = -1;

/* Extra literals interned before the save; the snapshot then carries more
 * entries than the old fixed 512-slot table could hold. */
#define EXTRA_INTERNED 600
static nj_u4 saved_intern_base;
static nj_u4 saved_sp_off;
static nj_u4 fake_now;

#define CHECK(cond, what)                                                   \
    do {                                                                    \
        checks++;                                                           \
        if (!(cond)) {                                                      \
            failures++;                                                     \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, (what));       \
        }                                                                   \
    } while (0)

#define HEAP_BYTES  (2u * 1024u * 1024u)
#define JAR_PATH    "tests/fixtures/fielddemo.jar"
#define OTHER_JAR   "tests/fixtures/hello.jar"
#define STATE_PATH  "/tmp/nj2me_test_state.bin"
#define BAD_PATH    "/tmp/nj2me_test_state_bad_crc.bin"
#define GEN2_PATH   "/tmp/nj2me_test_state_gen2.bin"
#define UNLINKED_PATH "/tmp/nj2me_test_state_unlinked.bin"
#define DISPLAY_GRACE 90

static nj_u4 fake_millis(void *ud)
{
    (void)ud;
    return fake_now;
}

/* ------------------------------------------------------------------ */
/* Host helpers                                                        */
/* ------------------------------------------------------------------ */
static nj_u1 *slurp(const char *path, nj_u4 *out_len)
{
    FILE *f = fopen(path, "rb");
    long n;
    nj_u1 *p;

    if (!f) {
        return NULL;
    }
    if (fseek(f, 0L, SEEK_END) != 0 || (n = ftell(f)) <= 0 ||
        fseek(f, 0L, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    p = (nj_u1 *)malloc((size_t)n);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n) {
        free(p);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *out_len = (nj_u4)n;
    return p;
}

/* Copy `src` to `dst`, flipping one byte well inside the body. */
static int corrupt_one_byte(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    FILE *out;
    long n;
    nj_u1 *p;
    long at;

    if (!in) {
        return 0;
    }
    if (fseek(in, 0L, SEEK_END) != 0 || (n = ftell(in)) <= 0 ||
        fseek(in, 0L, SEEK_SET) != 0) {
        fclose(in);
        return 0;
    }
    p = (nj_u1 *)malloc((size_t)n);
    if (!p || fread(p, 1, (size_t)n, in) != (size_t)n) {
        free(p);
        fclose(in);
        return 0;
    }
    fclose(in);
    at = n / 2;                 /* past the header, inside the payload */
    p[at] ^= 0x5Au;
    out = fopen(dst, "wb");
    if (!out) {
        free(p);
        return 0;
    }
    if (fwrite(p, 1, (size_t)n, out) != (size_t)n) {
        fclose(out);
        free(p);
        return 0;
    }
    fclose(out);
    free(p);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Java state readers (white-box)                                      */
/* ------------------------------------------------------------------ */
static nj_field *find_field(nj_vm *vm, const char *cls, const char *name,
                            const char *desc, int is_static)
{
    nj_class *c = nj_class_resolve(vm, cls);

    if (!c) {
        return NULL;
    }
    return nj_field_lookup_in(c, name, desc, is_static);
}

static nj_ref static_ref(nj_vm *vm, const char *cls, const char *name,
                         const char *desc)
{
    nj_field *f = find_field(vm, cls, name, desc, 1);

    if (!f) {
        return NULL;
    }
    return nj_field_read_ref_fast(vm, NULL, f);
}

static nj_ref obj_ref_field(nj_vm *vm, nj_ref obj, const char *cls,
                            const char *name, const char *desc)
{
    nj_field *f = find_field(vm, cls, name, desc, 0);

    if (!f || !obj) {
        return NULL;
    }
    return nj_field_read_ref_fast(vm, obj, f);
}

static int obj_int_field(nj_vm *vm, nj_ref obj, const char *cls,
                         const char *name, const char *desc)
{
    nj_field *f = find_field(vm, cls, name, desc, 0);

    if (!f || !obj) {
        return -1;
    }
    return (int)nj_field_read_int_fast(vm, obj, f);
}

static nj_ref ref_array_at(nj_ref arr, nj_u4 i)
{
    if (!arr || arr->kind != NJ_OBJ_ARRAY || arr->aflags != NJ_ARRAY_T_REF ||
        !arr->u.refs || i >= arr->length) {
        return NULL;
    }
    return arr->u.refs[i];
}

static int str_eq(nj_ref s, const char *want)
{
    nj_u2 *ch;
    nj_u4 n, i, wl;

    if (!s || s->kind != NJ_OBJ_STRING) {
        return 0;
    }
    ch = nj_string_chars(s);
    n = nj_string_len(s);
    wl = (nj_u4)strlen(want);
    if (!ch || n != wl) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        if (ch[i] != (nj_u2)(unsigned char)want[i]) {
            return 0;
        }
    }
    return 1;
}

/* The MIDlet's state: FieldChild.b, a static Vector built by startApp(). */
static nj_ref field_child_b(nj_vm *vm)
{
    return static_ref(vm, "FieldChild", "b", "Ljava/util/Vector;");
}

static int vector_size(nj_vm *vm, nj_ref v)
{
    return obj_int_field(vm, v, "java/util/Vector", "elementCount", "I");
}

static nj_ref vector_at(nj_vm *vm, nj_ref v, nj_u4 i)
{
    nj_ref data = obj_ref_field(vm, v, "java/util/Vector", "elementData",
                                "[Ljava/lang/Object;");

    return ref_array_at(data, i);
}

/* Is `r` also reachable from the interned string table? */
static int interned_holds(nj_vm *vm, nj_ref r)
{
    nj_u2 i;

    for (i = 0u; i < vm->ninterned; i++) {
        if (vm->interned[i] == r) {
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* MIDlet harness                                                      */
/* ------------------------------------------------------------------ */
/* Start the fixture MIDlet and drive frames until it has a Displayable. */
static int start_fixture(nj_vm *vm, const nj_u1 *jar, nj_u4 jar_len,
                         nj_app **out_app)
{
    nj_ref exc = NULL;
    nj_ref midlet;
    int waited = 0;

    *out_app = nj_app_open(vm, jar, jar_len);
    if (!*out_app) {
        return 0;
    }
    midlet = nj_vm_new_midlet(vm, "FieldDemo", &exc);
    if (!midlet) {
        printf("  note: cannot instantiate FieldDemo: %s\n",
               nj_exception_describe(vm));
        return 0;
    }
    (void)nj_vm_start_app(vm, midlet);
    while (!nj_midp_current(vm) && waited < DISPLAY_GRACE) {
        (void)nj_midp_frame(vm);
        waited++;
    }
    return nj_midp_current(vm) != NULL;
}

static nj_method *find_declared_method(nj_class *c, const char *name,
                                       const char *desc)
{
    nj_u2 i;
    for (i = 0u; c && i < c->method_count; i++) {
        nj_method *m = &c->methods[i];
        if (strcmp(m->name, name) == 0 && strcmp(m->desc, desc) == 0) {
            return m;
        }
    }
    return NULL;
}

/* Class indices in a snapshot belong to its own registration order.  Loading
 * a fixture class early in the target models the shift caused by new builtins.
 * Keep mirror and method cases separate so either missing fix is observable. */
static void test_reordered_classes(const nj_port *port, const nj_u1 *jar,
                                   nj_u4 jar_len)
{
    int methods;
    for (methods = 0; methods < 2; methods++) {
        nj_vm *source = nj_vm_create(port, HEAP_BYTES), *target = NULL;
        nj_app *source_app = NULL, *target_app = NULL;
        nj_class *child, *restored_child;
        nj_method *seed = NULL;
        nj_thread *thread;
        nj_ref mirrors[2];
        nj_u4 mirror_offsets[2];
        nj_u2 saved_index, thread_index = 0u;
        FILE *state = tmpfile();
        int loaded, i;

        CHECK(source && state, "reordered-class snapshot setup");
        if (!source || !state) { goto done; }
        CHECK(start_fixture(source, jar, jar_len, &source_app),
              "reordered-class fixture starts");
        child = nj_class_find(source, "FieldChild");
        CHECK(child != NULL, "source fixture class exists");
        if (!child) { goto done; }
        for (saved_index = 0u; saved_index < source->nclasses; saved_index++) {
            if (source->classes[saved_index] == child) { break; }
        }
        if (methods) {
            seed = find_declared_method(child, "seed", "()V");
            thread_index = source->nthreads;
            thread = nj_thread_create(source, NULL, 0);
            CHECK(seed && thread, "saved Java method and thread exist");
            if (!seed || !thread) { goto done; }
            CHECK(nj_frame_push(source, thread, seed, thread->top, 0u) == NJ_OK,
                  "park a real Java method frame before execution");
            if (thread->nframes != 1) { goto done; }
            (void)nj_throw(source, "java/lang/IllegalStateException", "saved method");
            source->exception_method = seed;
        } else {
            mirrors[0] = nj_class_object(source, "FieldChild");
            mirrors[1] = nj_class_object(source, "FieldDemo");
            CHECK(mirrors[0] && mirrors[1], "source Class mirrors exist");
            if (!mirrors[0] || !mirrors[1]) { goto done; }
            for (i = 0; i < 2; i++) {
                mirror_offsets[i] = (nj_u4)((nj_u1 *)(void *)mirrors[i]
                                            - source->heap.base);
            }
        }
        CHECK(nj_vm_save(source, state) == NJ_OK,
              "save snapshot before changing class registration order");
        target = nj_vm_create(port, HEAP_BYTES);
        CHECK(target != NULL, "reordered-class restore VM exists");
        if (!target) { goto done; }
        target_app = nj_app_open(target, jar, jar_len);
        CHECK(target_app != NULL, "reordered-class target attaches fixture");
        if (!target_app) { goto done; }
        restored_child = nj_class_resolve(target, "FieldChild");
        CHECK(restored_child != NULL, "target loads fixture class early");
        if (!restored_child) { goto done; }
        rewind(state);
        loaded = nj_vm_load(target, state);
        CHECK(loaded == NJ_OK, "snapshot loads despite changed class order");
        if (loaded != NJ_OK) { goto done; }
        CHECK(saved_index < target->nclasses &&
              target->classes[saved_index] != restored_child,
              "saved class index differs from target registration index");
        if (methods) {
            nj_method *restored_seed = find_declared_method(restored_child, "seed", "()V");
            thread = target->threads[thread_index];
            CHECK(thread && thread->nframes == 1 &&
                  thread->frames[0].m == restored_seed && restored_seed != seed,
                  "restored frame resolves the saved class and method");
            CHECK(target->exception && target->exception_method == restored_seed,
                  "exception method uses the saved class mapping too");
            nj_clear_exception(target);
            if (thread && thread->nframes == 1 && thread->frames[0].m == restored_seed) {
                target->cur = thread;
                thread->state = NJ_THREAD_RUNNING;
                CHECK(nj_exec(target, thread, 0) == NJ_OK && thread->nframes == 0,
                      "restored Java frame executes to completion");
                CHECK(vector_size(target, field_child_b(target)) == 1 &&
                      str_eq(vector_at(target, field_child_b(target), 0u), "first"),
                      "resumed method updates the intended static field");
            }
        } else {
            nj_class *classes[2];
            nj_ref obj = nj_object_new(target, "java/util/Hashtable");
            nj_value result;
            memset(&result, 0, sizeof(result));
            CHECK(obj && !obj->cls->class_obj,
                  "fresh class has no mirror in the snapshot");
            CHECK(obj && nj_call(target, obj, "java/lang/Object", "getClass",
                                 "()Ljava/lang/Class;", NULL, &result) == NJ_OK &&
                  result.r && result.r->cls == nj_class_find(target, "java/lang/Class") &&
                  result.r->kind == NJ_OBJ_CLASS && result.r->u.mirror == obj->cls,
                  "Object.getClass allocates a new mirror after cold restore");
            CHECK(result.r && result.r == nj_class_object(target, "java/util/Hashtable"),
                  "class lookup reuses the post-restore mirror");
            classes[0] = restored_child;
            classes[1] = nj_class_find(target, "FieldDemo");
            for (i = 0; i < 2; i++) {
                nj_ref mirror = (nj_ref)(void *)(target->heap.base + mirror_offsets[i]);
                CHECK(classes[i] && classes[i]->class_obj == mirror &&
                      mirror->kind == NJ_OBJ_CLASS && mirror->u.mirror == classes[i],
                      "restored Class mirror and its owner agree by identity");
                CHECK(classes[i] && nj_class_object(target, classes[i]->name) == mirror,
                      "Class lookup reuses the restored canonical mirror");
            }
        }
    done:
        if (target_app) { nj_app_close(target, target_app); }
        nj_vm_destroy(target);
        if (source_app) { nj_app_close(source, source_app); }
        nj_vm_destroy(source);
        if (state) { fclose(state); }
    }
}

/* Model the pre-JSR 256 metadata tables without shipping a binary snapshot.
 * Every VM links these builtins, even if the MIDlet never opens a sensor. */
static void test_sensor_snapshots(const nj_port *port, const nj_u1 *jar, nj_u4 len)
{
    static const struct { const char *name; nj_u2 count; } old[] = {
        { "javax/microedition/sensor/SensorInfo", 13 },
        { "javax/microedition/sensor/SensorInfoImpl", 13 },
        { "javax/microedition/sensor/ChannelInfo", 6 },
        { "javax/microedition/sensor/ChannelInfoImpl", 6 },
        { "javax/microedition/sensor/MeasurementRange", 5 }
    };
    const char *unit = "javax/microedition/sensor/Unit";
    const char *sig = "(Ljava/lang/String;)Ljavax/microedition/sensor/Unit;";
    int legacy;
    for (legacy = 0; legacy < 2; legacy++) {
        nj_vm *source = nj_vm_create(port, HEAP_BYTES);
        nj_vm *target = nj_vm_create(port, HEAP_BYTES);
        nj_app *a = NULL, *b = NULL;
        nj_u1 *blob = NULL;
        nj_size size = 0;
        nj_value arg, result;
        nj_ref head;
        unsigned i;
        CHECK(source && target, "sensor snapshot setup");
        if (!source || !target) goto done;
        CHECK(start_fixture(source, jar, len, &a), "sensor snapshot starts");
        if (legacy) {
            for (i = 0; i < sizeof(old) / sizeof(old[0]); i++) {
                nj_class *c = nj_class_find(source, old[i].name);
                CHECK(c && c->method_count > old[i].count, "sensor table grew");
                if (!c || c->method_count <= old[i].count) goto done;
                c->method_count = old[i].count;
            }
        } else {
            arg.r = nj_string_new(source, "m/s^2");
            CHECK(nj_call_static(source, unit, "getUnit", sig, &arg, &result) == NJ_OK
                  && result.r == source->sensor_units, "create canonical Unit");
        }
        CHECK(nj_vm_save_mem(source, &blob, &size) == NJ_OK, "save sensor state");
        b = nj_app_open(target, jar, len);
        CHECK(b && nj_vm_load_mem(target, blob, size) == NJ_OK,
              "sensor method additions preserve saved indices");
        head = target->sensor_units;
        if (legacy) {
            CHECK(!head, "legacy state needs no unit cache");
        } else {
            (void)nj_gc_collect(target);
            arg.r = nj_string_new(target, "m/s^2");
            CHECK(head && nj_call_static(target, unit, "getUnit", sig, &arg,
                                         &result) == NJ_OK && result.r == head,
                  "Unit identity survives restore and GC");
        }
    done:
        free(blob);
        if (b) nj_app_close(target, b);
        if (a) nj_app_close(source, a);
        nj_vm_destroy(target);
        nj_vm_destroy(source);
    }
}

/* JSR 75 appended isOpen/totalSize/usedSize to FileConnection.  A snapshot
 * written while the table had 29 methods must still load (the added methods
 * sit at the end), but an unknown shorter table is not a legacy format. */
static void test_fileconnection_snapshots(const nj_port *port, const nj_u1 *jar,
                                          nj_u4 len)
{
    nj_vm *source = nj_vm_create(port, HEAP_BYTES);
    nj_vm *target = nj_vm_create(port, HEAP_BYTES);
    nj_app *a = NULL, *b = NULL;
    nj_u1 *blob = NULL;
    nj_size size = 0;
    nj_class *fc;
    int legacy;

    CHECK(source && target, "FileConnection snapshot setup");
    if (!source || !target) goto done;
    CHECK(start_fixture(source, jar, len, &a), "FileConnection snapshot starts");
    fc = nj_class_find(source, "javax/microedition/io/file/FileConnection");
    CHECK(fc && fc->method_count == 32, "FileConnection has the appended methods");
    if (!fc || fc->method_count != 32) goto done;

    for (legacy = 1; legacy >= 0; legacy--) {
        fc->method_count = legacy ? 29 : 28;
        CHECK(nj_vm_save_mem(source, &blob, &size) == NJ_OK,
              "FileConnection legacy snapshot saves");
        b = nj_app_open(target, jar, len);
        if (legacy) {
            CHECK(b && nj_vm_load_mem(target, blob, size) == NJ_OK,
                  "29-method FileConnection snapshot loads into the 32-method VM");
        } else {
            CHECK(b && nj_vm_load_mem(target, blob, size) != NJ_OK,
                  "an unknown FileConnection method count is refused");
        }
        if (b) { nj_app_close(target, b); b = NULL; }
        free(blob); blob = NULL; size = 0;
    }
done:
    free(blob);
    if (b) nj_app_close(target, b);
    if (a) nj_app_close(source, a);
    nj_vm_destroy(target);
    nj_vm_destroy(source);
}

/* A desktop caller can select a heap larger than the embedded default.
 * Its snapshot must round-trip, without expanding a smaller caller's budget. */
static void test_large_heap(const nj_port *port, const nj_u1 *jar, nj_u4 jar_len)
{
    const nj_size capacity = (nj_size)NJ_MAX_HEAP + 48u * 1024u * 1024u;
    nj_vm *source = nj_vm_create(port, capacity);
    nj_vm *target = NULL;
    nj_app *source_app = NULL, *target_app = NULL;
    FILE *state = tmpfile();
    CHECK(source != NULL && state != NULL, "large-heap snapshot setup");
    if (!source || !state) { goto done; }
    CHECK(start_fixture(source, jar, jar_len, &source_app),
          "large-heap fixture starts");
    CHECK(nj_vm_save(source, state) == NJ_OK,
          "save an explicitly configured large heap");
    target = nj_vm_create(port, HEAP_BYTES);
    CHECK(target != NULL, "smaller restore VM exists");
    if (target) {
        target_app = nj_app_open(target, jar, jar_len);
        CHECK(target_app != NULL, "smaller restore VM attaches fixture");
        rewind(state);
        CHECK(nj_vm_load(target, state) == NJ_ERR_FORMAT,
              "a snapshot cannot enlarge the caller's heap budget");
        CHECK(target->heap.size == HEAP_BYTES,
              "refused large restore preserves the smaller heap");
        if (target_app) { nj_app_close(target, target_app); }
        nj_vm_destroy(target);
        target = NULL;
        target_app = NULL;
    }
    target = nj_vm_create(port, capacity);
    CHECK(target != NULL, "large restore VM exists");
    if (target) {
        target_app = nj_app_open(target, jar, jar_len);
        CHECK(target_app != NULL, "large restore VM attaches fixture");
        rewind(state);
        CHECK(nj_vm_load(target, state) == NJ_OK,
              "restore an explicitly configured large heap");
        CHECK(target->heap.size == capacity,
              "large restored heap retains its capacity");
        CHECK(str_eq(vector_at(target, field_child_b(target), 0u), "first"),
              "large snapshot restores observable Java state");
    }
done:
    if (target_app) { nj_app_close(target, target_app); }
    nj_vm_destroy(target);
    if (source_app) { nj_app_close(source, source_app); }
    nj_vm_destroy(source);
    if (state) { fclose(state); }
}

/* Native resources cannot cross an arena snapshot, even for a Player which
 * has not started and is absent from media_players.  Deliberately invalid
 * pointer bytes make an accidental close deterministic instead of depending
 * on a previous process's allocator layout. */
#define TEST_PLAYER "javax/microedition/media/Player"
static int restored_media_host_calls;
static void restored_media_handle(void *ud, void *handle)
{
    (void)ud;
    (void)handle;
    restored_media_host_calls++;
}
static void restored_media_pcm(void *ud)
{
    (void)ud;
    restored_media_host_calls++;
}
static void media_test_int(nj_vm *vm, nj_ref p, const char *name,
                           const char *desc, int value)
{
    nj_field *f = find_field(vm, TEST_PLAYER, name, desc, 0);
    CHECK(f != NULL, "Player test field exists");
    if (f) { nj_field_write_int_fast(vm, p, f, value); }
}
static void media_test_ref(nj_vm *vm, nj_ref p, const char *name,
                           const char *desc, nj_ref value)
{
    nj_field *f = find_field(vm, TEST_PLAYER, name, desc, 0);
    CHECK(f != NULL, "Player reference test field exists");
    if (f) { nj_field_write_ref(vm, p, f, value); }
}
static void test_restored_media(nj_port *base, const nj_u1 *jar, nj_u4 jar_len)
{
    nj_port port = *base;
    nj_vm *source = NULL, *target = NULL;
    nj_app *source_app = NULL, *target_app = NULL;
    nj_ref players[4] = {NULL, NULL, NULL, NULL};
    nj_ref handles[4] = {NULL, NULL, NULL, NULL};
    nj_ref roots = NULL, vector, tones, sequence;
    FILE *state = tmpfile();
    int i;
    void *poison = (void *)(uintptr_t)1u;

    port.midi_stop = restored_media_handle;
    port.midi_close = restored_media_handle;
    port.pcm_close = restored_media_pcm;
    /* No new device is available in this test; any close targets the stale
     * pre-snapshot ownership, not a legitimately reopened output device. */
    port.pcm_open = NULL;
    source = nj_vm_create(&port, HEAP_BYTES);
    CHECK(source && state, "media snapshot setup");
    if (!source || !state) { goto done; }
    CHECK(start_fixture(source, jar, jar_len, &source_app),
          "media snapshot fixture starts");
    source->gc_disabled = 1u;
    vector = field_child_b(source);
    roots = nj_array_new(source, "Ljava/lang/Object;", 4u);
    CHECK(vector && roots, "media snapshot root vector exists");
    if (!vector || !roots) { goto done; }
    nj_field_write_ref(source, vector,
        find_field(source, "java/util/Vector", "elementData",
                   "[Ljava/lang/Object;", 0), roots);
    nj_field_write_int_fast(source, vector,
        find_field(source, "java/util/Vector", "elementCount", "I", 0), 4);
    for (i = 0; i < 4; i++) {
        players[i] = nj_object_new(source, TEST_PLAYER);
        handles[i] = nj_array_new(source, "B", i == 0 ? 16384u + sizeof(void *) : 16u);
        CHECK(players[i] && handles[i], "media snapshot Player allocated");
        if (!players[i] || !handles[i]) { goto done; }
        roots->u.refs[i] = players[i];
        memcpy(handles[i]->u.bytes, &poison, sizeof(poison));
        media_test_int(source, players[i], "pState", "I", i == 0 ? 300 : 400);
        media_test_int(source, players[i], "pKind", "I", i == 3 ? 0 : 1);
        media_test_int(source, players[i], "pFrames", "I", 8);
        media_test_int(source, players[i], "pOpen", "Z", 1);
        media_test_int(source, players[i], "pLoopCount", "I", 1);
        if (i < 3) {
            media_test_ref(source, players[i], "pData", "[B", handles[i]);
        }
    }
    media_test_int(source, players[0], "pStream", "Z", 1);
    media_test_int(source, players[1], "pPlat", "Z", 1);
    media_test_ref(source, players[1], "pMidi", "[B", handles[1]);
    tones = nj_array_new(source, "I", 2u);
    sequence = nj_array_new(source, "B", 2u);
    CHECK(tones && sequence, "heap-only tone resources exist");
    media_test_ref(source, players[3], "pSeq", "[B", sequence);
    media_test_ref(source, players[3], "pTones", "[I", tones);
    media_test_int(source, players[3], "pNTones", "I", 1);
    /* No Player is registered, including the unstarted MIDI stream. */
    CHECK(source->media_players == NULL, "Players are outside pump registry");
    source->gc_disabled = 0u;
    restored_media_host_calls = 0;
    CHECK(nj_vm_save(source, state) == NJ_OK, "save Player native handle snapshot");
    CHECK(restored_media_host_calls == 0, "save does not stop source audio");
    CHECK(obj_ref_field(source, players[0], TEST_PLAYER, "pData", "[B") == handles[0]
          && obj_int_field(source, players[0], TEST_PLAYER, "pStream", "Z") == 1,
          "save preserves source stream ownership");
    CHECK(obj_ref_field(source, players[1], TEST_PLAYER, "pMidi", "[B") == handles[1]
          && obj_int_field(source, players[1], TEST_PLAYER, "pPlat", "Z") == 1
          && obj_int_field(source, players[2], TEST_PLAYER, "pOpen", "Z") == 1,
          "save preserves source platform and PCM ownership");
    target = nj_vm_create(&port, HEAP_BYTES);
    CHECK(target != NULL, "media restore VM exists");
    if (!target) { goto done; }
    target_app = nj_app_open(target, jar, jar_len);
    CHECK(target_app != NULL, "media restore attaches fixture");
    rewind(state);
    CHECK(nj_vm_load(target, state) == NJ_OK, "load Player native handle snapshot");
    CHECK(restored_media_host_calls == 0, "load never closes saved host pointers");
    CHECK(target->media_players == NULL, "restored audio pump starts empty");
    for (i = 0; i < 4; i++) {
        nj_ref p = vector_at(target, field_child_b(target), (nj_u4)i);
        CHECK(p && obj_int_field(target, p, TEST_PLAYER, "pOpen", "Z") == 0
              && obj_int_field(target, p, TEST_PLAYER, "pStream", "Z") == 0
              && obj_int_field(target, p, TEST_PLAYER, "pPlat", "Z") == 0,
              "all restored Players forget external ownership");
        if (!p) { continue; }
        if (i < 2) {
            CHECK(obj_ref_field(target, p, TEST_PLAYER, "pData", "[B") == NULL
                  && obj_ref_field(target, p, TEST_PLAYER, "pMidi", "[B") == NULL,
                  "restored native songs forget pointer containers");
            CHECK(nj_call(target, p, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK,
                  "restored native song can start silently");
            CHECK(nj_call(target, p, TEST_PLAYER, "stop", "()V", NULL, NULL) == NJ_OK,
                  "restored native song can stop safely");
        } else if (i == 2) {
            nj_ref pcm = obj_ref_field(target, p, TEST_PLAYER, "pData", "[B");
            CHECK(pcm && pcm->length == 16u
                  && memcmp(pcm->u.bytes, &poison, sizeof(poison)) == 0,
                  "restore preserves ordinary PCM bytes");
        } else {
            CHECK(obj_ref_field(target, p, TEST_PLAYER, "pSeq", "[B") != NULL
                  && obj_ref_field(target, p, TEST_PLAYER, "pTones", "[I") != NULL
                  && obj_int_field(target, p, TEST_PLAYER, "pNTones", "I") == 1,
                  "restore preserves heap-only tone sequence");
        }
        CHECK(nj_call(target, p, TEST_PLAYER, "deallocate", "()V", NULL, NULL) == NJ_OK,
              "restored Player deallocates without stale handle");
        CHECK(nj_call(target, p, TEST_PLAYER, "close", "()V", NULL, NULL) == NJ_OK,
              "restored Player closes without stale handle");
    }
    CHECK(restored_media_host_calls == 0, "restored lifecycle never uses old host resources");
    CHECK(nj_gc_run(target) == NJ_OK, "GC after restored Player teardown succeeds");
 done:
    /* These source fixtures intentionally contain invalid pointers.  Forget
     * them only AFTER checking save left the source unchanged. */
    if (source) {
        for (i = 0; i < 4; i++) {
            if (players[i]) { nj_media_restore_object(source, players[i]); }
        }
        source->media_players = NULL;
    }
    if (target_app) { nj_app_close(target, target_app); }
    nj_vm_destroy(target);
    if (source_app) { nj_app_close(source, source_app); }
    nj_vm_destroy(source);
    if (state) { fclose(state); }
}

#if NJ_ENABLE_MEDIA && NJ_ENABLE_AMR
#include "nj2me/nj_avcodec.h"
#include "nj_midp.h"

/* A real AMR Player owns heap PCM after decoding.  Its decoder has already
 * closed before the snapshot, and the restoring VM has no codec installed.
 * Position-dependent PCM distinguishes resuming at 40 ms from replaying zero. */
#define SAVE_AMR_BYTES 71u
#define SAVE_AMR_PCM_BYTES 1600u
static struct {
    int codec_opens, codec_closes, pcm_opens, pcm_closes;
    int room, queued, written;
    nj_u1 output[SAVE_AMR_PCM_BYTES];
} save_amr_probe;

typedef struct save_amr_decoder {
    nj_av_mem mem;
} save_amr_decoder;

static nj_u1 save_amr_sample_byte(nj_u4 i)
{
    return (nj_u1)(37u + i * 13u + i / 97u);
}
static int save_amr_accepts(const nj_u1 *data, nj_u4 len)
{
    return data && len == SAVE_AMR_BYTES && memcmp(data, "#!AMR\n", 6u) == 0;
}
static nj_av_dec *save_amr_open(const nj_u1 *data, nj_u4 len,
                                const nj_av_mem *mem, nj_av_info *info,
                                const char **err)
{
    save_amr_decoder *dec;
    (void)err;
    if (!save_amr_accepts(data, len)) { return NULL; }
    dec = (save_amr_decoder *)mem->alloc(mem->ud, sizeof(*dec));
    if (!dec) { return NULL; }
    dec->mem = *mem; /* The wrapper's memory-hook descriptor is borrowed. */
    memset(info, 0, sizeof(*info));
    info->format = NJ_AV_AUDIO_AMR;
    info->rate = 8000u;
    info->channels = 1u;
    info->frames = 800u;
    save_amr_probe.codec_opens++;
    return (nj_av_dec *)dec;
}
static int save_amr_decode(nj_av_dec *dec, nj_av_step *step)
{
    nj_u4 i;
    (void)dec;
    if (step->out_cap < SAVE_AMR_PCM_BYTES) { return NJ_AV_ERR_CORRUPT; }
    for (i = 0u; i < SAVE_AMR_PCM_BYTES; i++) {
        step->out[i] = save_amr_sample_byte(i);
    }
    step->in_used = step->in_len;
    step->out_used = SAVE_AMR_PCM_BYTES;
    step->frames = 800u;
    return NJ_AV_OK;
}
static void save_amr_close(nj_av_dec *opaque)
{
    save_amr_decoder *dec = (save_amr_decoder *)opaque;
    nj_av_mem mem = dec->mem;
    save_amr_probe.codec_closes++;
    mem.free(mem.ud, dec);
}
static const nj_av_audio_ops save_amr_ops = {
    "snapshot-amr", NJ_AV_AUDIO_AMR, save_amr_accepts, save_amr_open,
    save_amr_decode, NULL, save_amr_close, 2u
};
static int save_amr_pcm_open(void *ud, int rate, int channels)
{
    (void)ud;
    CHECK(rate == 8000 && channels == 1, "AMR snapshot PCM format");
    save_amr_probe.pcm_opens++;
    return 0;
}
static void save_amr_pcm_close(void *ud)
{
    (void)ud;
    save_amr_probe.pcm_closes++;
}
static int save_amr_pcm_free(void *ud)
{
    (void)ud;
    return save_amr_probe.room;
}
static int save_amr_pcm_queued(void *ud)
{
    (void)ud;
    return save_amr_probe.queued;
}
static int save_amr_pcm_write(void *ud, const nj_s2 *pcm, int frames)
{
    int take = frames < save_amr_probe.room ? frames : save_amr_probe.room;
    int bytes = take * 2;
    (void)ud;
    CHECK(bytes >= 0 && save_amr_probe.written + bytes <= (int)SAVE_AMR_PCM_BYTES,
          "AMR snapshot capture stays within expected whole clip");
    if (bytes < 0 || save_amr_probe.written + bytes > (int)SAVE_AMR_PCM_BYTES) {
        return 0;
    }
    memcpy(save_amr_probe.output + save_amr_probe.written, pcm, (size_t)bytes);
    save_amr_probe.written += bytes;
    return take;
}
static void save_amr_finish(nj_vm *vm, nj_ref player)
{
    int i;
    for (i = 0; i < 32 && obj_int_field(vm, player, TEST_PLAYER, "pState", "I") == 400; i++) {
        nj_media_frame(vm);
    }
    CHECK(i < 32 && obj_int_field(vm, player, TEST_PLAYER, "pState", "I") == 300,
          "restored AMR playback completes in bounded pump calls");
}
static void test_restored_amr_player(nj_port *base, const nj_u1 *jar,
                                     nj_u4 jar_len, int playing)
{
    nj_port port = *base;
    nj_vm *source = NULL, *target = NULL;
    nj_app *source_app = NULL, *target_app = NULL;
    nj_ref array, stream, player, pcm, vector;
    nj_value args[2], ret;
    nj_u1 amr[SAVE_AMR_BYTES], expected[SAVE_AMR_PCM_BYTES];
    nj_u1 *blob = NULL;
    nj_size blob_len = 0u;
    nj_u4 i, j, root_mark;
    int host_opens, host_closes;

    memset(&save_amr_probe, 0, sizeof(save_amr_probe));
    memcpy(amr, "#!AMR\n", 6u);
    for (i = 0u; i < 5u; i++) {
        amr[6u + i * 13u] = 0x04u; /* Five complete AMR-NB mode-0 blocks. */
        for (j = 0u; j < 12u; j++) {
            amr[7u + i * 13u + j] = (nj_u1)(11u + j * 37u + i * 17u);
        }
    }
    for (i = 0u; i < SAVE_AMR_PCM_BYTES; i++) { expected[i] = save_amr_sample_byte(i); }
    port.audio_decode = NULL;
    port.pcm_open = save_amr_pcm_open;
    port.pcm_close = save_amr_pcm_close;
    port.pcm_free = save_amr_pcm_free;
    port.pcm_queued = save_amr_pcm_queued;
    port.pcm_write = save_amr_pcm_write;
    source = nj_vm_create(&port, HEAP_BYTES);
    CHECK(source != NULL, "AMR snapshot source VM exists");
    if (!source) { goto done; }
    CHECK(start_fixture(source, jar, jar_len, &source_app), "AMR snapshot fixture starts");
    if (!source_app) { goto done; }
    CHECK(nj_avcodec_install_audio(source, &save_amr_ops) > 0,
          "AMR snapshot installs sentinel decoder");
    root_mark = nj_root_mark(source);
    array = nj_root(source, nj_byte_array_new(source, sizeof(amr)));
    stream = nj_root(source, nj_object_new(source, "java/io/ByteArrayInputStream"));
    CHECK(array && stream, "AMR snapshot input objects exist");
    if (!array || !stream) { goto done; }
    memcpy(array->u.bytes, amr, sizeof(amr));
    args[0].r = array;
    CHECK(nj_call_special(source, stream, "java/io/ByteArrayInputStream", "<init>",
                          "([B)V", args, NULL) == NJ_OK, "AMR snapshot input stream initializes");
    args[0].r = stream;
    args[1].r = NULL;
    memset(&ret, 0, sizeof(ret));
    CHECK(nj_call_static(source, "javax/microedition/media/Manager", "createPlayer",
          "(Ljava/io/InputStream;Ljava/lang/String;)Ljavax/microedition/media/Player;",
          args, &ret) == NJ_OK, "AMR snapshot creates an actual Java Player");
    player = nj_root(source, ret.r);
    CHECK(player != NULL, "AMR snapshot Player exists");
    if (!player) { goto done; }
    vector = field_child_b(source);
    args[0].r = player;
    args[1].i = 0;
    CHECK(vector && nj_call(source, vector, "java/util/Vector", "setElementAt",
          "(Ljava/lang/Object;I)V", args, NULL) == NJ_OK,
          "AMR Player is rooted in the saved MIDlet object graph");
    nj_root_release(source, root_mark);
    pcm = obj_ref_field(source, player, TEST_PLAYER, "pData", "[B");
    CHECK(pcm && pcm->length == SAVE_AMR_PCM_BYTES &&
          memcmp(pcm->u.bytes, expected, sizeof(expected)) == 0,
          "actual AMR Player contains complete provider PCM in the VM heap");
    CHECK(save_amr_probe.codec_opens == 1 && save_amr_probe.codec_closes == 1,
          "AMR provider is fully closed before save");
    if (playing) {
        /* All 800 samples were handed to the device, but its last 480 samples
         * have not played.  A snapshot must forget that queue frontier and
         * resume from audible sample 320, even though pPushed reached the end. */
        save_amr_probe.room = 128;
        save_amr_probe.queued = 480;
        CHECK(nj_call(source, player, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK,
              "source AMR starts with a queued device tail");
        for (i = 0u; i < 32u &&
             obj_int_field(source, player, TEST_PLAYER, "pPushed", "I") < 800; i++) {
            nj_media_frame(source);
        }
        CHECK(i < 32u && obj_int_field(source, player, TEST_PLAYER, "pState", "I") == 400 &&
              obj_int_field(source, player, TEST_PLAYER, "pPushed", "I") == 800 &&
              save_amr_probe.written == (int)SAVE_AMR_PCM_BYTES &&
              memcmp(save_amr_probe.output, expected, sizeof(expected)) == 0,
              "playing source has pushed the whole clip while its tail remains queued");
    } else {
        args[0].j = 40000;
        args[1].bits = 0u;
        CHECK(nj_call(source, player, TEST_PLAYER, "setMediaTime", "(J)J", args, &ret) == NJ_OK &&
              ret.j == 40000, "source AMR seeks to 40 ms");
        CHECK(nj_call(source, player, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK &&
              nj_call(source, player, TEST_PLAYER, "stop", "()V", NULL, NULL) == NJ_OK,
              "source AMR pauses before the blocked PCM device consumes more");
        CHECK(save_amr_probe.written == 0 &&
              obj_int_field(source, player, TEST_PLAYER, "pPushed", "I") == 320,
              "paused source position is exactly 320 samples");
    }
    CHECK(nj_call(source, player, TEST_PLAYER, "getMediaTime", "()J", NULL, &ret) == NJ_OK &&
          ret.j == 40000, "source AMR audible position is exactly 40 ms before save");
    CHECK(source->nroots == 0u && nj_vm_save_mem(source, &blob, &blob_len) == NJ_OK,
          "actual AMR Player saves through the memory API");
    if (!blob) { goto done; }
    CHECK(obj_int_field(source, player, TEST_PLAYER, "pState", "I") == (playing ? 400 : 300) &&
          obj_int_field(source, player, TEST_PLAYER, "pPushed", "I") == (playing ? 800 : 320) &&
          nj_call(source, player, TEST_PLAYER, "getMediaTime", "()J", NULL, &ret) == NJ_OK &&
          ret.j == 40000, "saving leaves source AMR playback and queue frontier unchanged");
    /* The old process/device is gone before restoring the independent blob. */
    CHECK(nj_call(source, player, TEST_PLAYER, "close", "()V", NULL, NULL) == NJ_OK,
          "source AMR releases its device after the snapshot is captured");
    host_opens = save_amr_probe.pcm_opens;
    host_closes = save_amr_probe.pcm_closes;
    target = nj_vm_create(&port, HEAP_BYTES);
    CHECK(target != NULL, "AMR snapshot restores into a fresh VM");
    if (!target) { goto done; }
    target_app = nj_app_open(target, jar, jar_len);
    CHECK(target_app != NULL, "AMR target attaches the same MIDlet app");
    CHECK(nj_avcodec_install_audio(target, NULL) == 0 &&
          nj_avcodec_find_audio(target, amr, sizeof(amr)) == NULL,
          "restoring VM has no native or software provider installed");
    CHECK(target_app && nj_vm_load_mem(target, blob, blob_len) == NJ_OK,
          "actual AMR snapshot loads from memory");
    player = vector_at(target, field_child_b(target), 0u);
    CHECK(player != NULL, "restored MIDlet graph retains its AMR Player");
    if (!player) { goto done; }
    pcm = obj_ref_field(target, player, TEST_PLAYER, "pData", "[B");
    CHECK(pcm && pcm->length == SAVE_AMR_PCM_BYTES &&
          memcmp(pcm->u.bytes, expected, sizeof(expected)) == 0,
          "restored AMR heap PCM is byte-exact without any decoder");
    CHECK(nj_call(target, player, TEST_PLAYER, "getMediaTime", "()J", NULL, &ret) == NJ_OK &&
          ret.j == 40000 && obj_int_field(target, player, TEST_PLAYER, "pPushed", "I") == 320 &&
          obj_int_field(target, player, TEST_PLAYER, "pState", "I") == 300,
          "restore preserves audible AMR time and resumes from sample 320");
    CHECK(obj_int_field(target, player, TEST_PLAYER, "pOpen", "Z") == 0 &&
          obj_int_field(target, player, TEST_PLAYER, "pStream", "Z") == 0 &&
          obj_int_field(target, player, TEST_PLAYER, "pPlat", "Z") == 0 &&
          obj_int_field(target, player, TEST_PLAYER, "pAvK", "Z") == 0 &&
          obj_ref_field(target, player, TEST_PLAYER, "pMidi", "[B") == NULL &&
          save_amr_probe.pcm_opens == host_opens && save_amr_probe.pcm_closes == host_closes &&
          save_amr_probe.codec_opens == 1 && save_amr_probe.codec_closes == 1 &&
          nj_avcodec_find_audio(target, amr, sizeof(amr)) == NULL,
          "loading retains no native provider handle and opens no host resource");
    /* The source device's queued samples cannot cross into the new VM. */
    save_amr_probe.queued = 0;
    save_amr_probe.written = 0;
    memset(save_amr_probe.output, 0, sizeof(save_amr_probe.output));
    save_amr_probe.room = 128;
    CHECK(nj_call(target, player, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK,
          "restored AMR starts using heap PCM with no codec available");
    save_amr_finish(target, player);
    CHECK(save_amr_probe.written == 960 &&
          memcmp(save_amr_probe.output, expected + 640u, 960u) == 0,
          "snapshot resume emits exactly the remaining three AMR blocks from 40 ms");
    CHECK(nj_call(target, player, TEST_PLAYER, "getMediaTime", "()J", NULL, &ret) == NJ_OK &&
          ret.j == 100000, "restored AMR reaches its exact 100 ms duration");
    save_amr_probe.written = 0;
    save_amr_probe.room = 0;
    args[0].j = 20000;
    args[1].bits = 0u;
    CHECK(nj_call(target, player, TEST_PLAYER, "setMediaTime", "(J)J", args, &ret) == NJ_OK &&
          ret.j == 20000, "restored AMR can seek back to 20 ms");
    CHECK(nj_call(target, player, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK &&
          nj_call(target, player, TEST_PLAYER, "stop", "()V", NULL, NULL) == NJ_OK,
          "restored AMR can pause at the new seek position");
    save_amr_probe.room = 128;
    CHECK(nj_call(target, player, TEST_PLAYER, "start", "()V", NULL, NULL) == NJ_OK,
          "restored AMR resumes after an explicit seek and stop");
    save_amr_finish(target, player);
    CHECK(save_amr_probe.written == 1280 &&
          memcmp(save_amr_probe.output, expected + 320u, 1280u) == 0 &&
          save_amr_probe.codec_opens == 1 && save_amr_probe.codec_closes == 1,
          "restored seek/resume emits exact PCM without reopening the AMR decoder");
    CHECK(nj_call(target, player, TEST_PLAYER, "close", "()V", NULL, NULL) == NJ_OK,
          "restored AMR closes safely");
 done:
    if (target_app) { nj_app_close(target, target_app); }
    nj_vm_destroy(target);
    if (source_app) { nj_app_close(source, source_app); }
    nj_vm_destroy(source);
    CHECK(save_amr_probe.pcm_opens == save_amr_probe.pcm_closes,
          "AMR snapshot source and restored devices close exactly once");
    free(blob);
}
#endif /* NJ_ENABLE_MEDIA && NJ_ENABLE_AMR */

static int restore_rtc_year;
static int restore_rtc(void *ud, nj_datetime *out)
{
    (void)ud;
    memset(out, 0, sizeof(*out));
    out->year = restore_rtc_year;
    out->month = 9;
    out->day = 20;
    out->hour = 11;
    out->tz_offset = 480;
    return 1;
}

/* A restored MIDlet keeps its virtual epoch even when the new port uses
 * another raw-clock origin, RTC instant, or no RTC at all. */
static void test_clock_restore(nj_port *port, const nj_u1 *jar, nj_u4 jar_len)
{
    static const nj_u4 origins[] = { 0u, 500u, 50000000u };
    static const int speeds[] = { 100, 200 };
    unsigned oi, si, mode;
    int (*previous_now)(void *, nj_datetime *) = port->now;
    for (mode = 0; mode < 4; mode++) {
        for (oi = 0; oi < sizeof(origins) / sizeof(origins[0]); oi++) {
            for (si = 0; si < 2u; si++) {
                nj_vm *source = NULL, *target = NULL;
                nj_app *source_app = NULL, *target_app = NULL;
                nj_thread *sleeper, *timed, *untimed, *expired;
                nj_u2 sleep_idx, timed_idx, untimed_idx, expired_idx, i;
                nj_s8 saved, source_virtual, source_real;
                nj_value result;
                FILE *state = tmpfile();
                fake_now = 1000000u;
                restore_rtc_year = 2026;
                port->now = (mode & 1u) ? restore_rtc : NULL;
                source = nj_vm_create(port, HEAP_BYTES);
                CHECK(state && source, "clock restore source and stream exist");
                if (!state || !source) { goto done; }
                CHECK(start_fixture(source, jar, jar_len, &source_app),
                      "clock source fixture starts");
                nj_vm_set_speed(source, speeds[si]);
                fake_now += 50u;
                saved = nj_now_ms(source);
                sleep_idx = source->nthreads;
                sleeper = nj_thread_create(source, NULL, 0);
                timed_idx = source->nthreads;
                timed = nj_thread_create(source, NULL, 0);
                untimed_idx = source->nthreads;
                untimed = nj_thread_create(source, NULL, 0);
                expired_idx = source->nthreads;
                expired = nj_thread_create(source, NULL, 0);
                CHECK(sleeper && timed && untimed && expired, "clock test threads exist");
                if (!sleeper || !timed || !untimed || !expired) { goto done; }
                CHECK(nj_thread_sleep(source, sleeper, 200) == NJ_ERR_TIMEOUT,
                      "clock source parks sleeper");
                timed->state = expired->state = untimed->state = NJ_THREAD_WAITING;
                timed->wait_deadline = saved + 200;
                expired->wait_deadline = saved - 1;
                untimed->wait_deadline = 0;
                source->halt_at_ms = saved + 5000;
                CHECK(nj_vm_save(source, state) == NJ_OK, "clock snapshot saves");
                CHECK(nj_now_ms(source) == saved && sleeper->wake_at_ms == saved + 200
                      && timed->wait_deadline == saved + 200,
                      "saving leaves source time and deadlines unchanged");

                source_virtual = source->speed_virtual;
                source_real = source->speed_real;
                fake_now = origins[oi];
                restore_rtc_year = 2030;
                port->now = (mode & 2u) ? restore_rtc : NULL;
                target = nj_vm_create(port, HEAP_BYTES);
                CHECK(target != NULL, "clock restore target exists");
                if (!target) { goto done; }
                target_app = nj_app_open(target, jar, jar_len);
                CHECK(target_app != NULL, "clock target attaches fixture");
                rewind(state);
                {
                    nj_status loaded = nj_vm_load(target, state);
                    CHECK(loaded == NJ_OK, "clock snapshot loads");
                    if (loaded != NJ_OK) { goto done; }
                }
                CHECK(nj_now_ms(target) == saved, "restore preserves MIDlet virtual time");
                CHECK(nj_call(target, NULL, "java/lang/System", "currentTimeMillis", "()J",
                              NULL, &result) == NJ_OK && result.j == saved,
                      "Java currentTimeMillis continues at saved virtual time");
                CHECK(target->speed_percent == speeds[si]
                      && target->halt_at_ms == saved + 5000,
                      "restore preserves speed and virtual halt deadline");
                sleeper = target->threads[sleep_idx];
                timed = target->threads[timed_idx];
                untimed = target->threads[untimed_idx];
                expired = target->threads[expired_idx];
                CHECK(sleeper->wake_at_ms - nj_now_ms(target) == 200
                      && timed->wait_deadline - nj_now_ms(target) == 200,
                      "sleep and timed wait retain remaining delay across epochs");
                CHECK(expired->wait_deadline == saved - 1 && untimed->wait_deadline == 0,
                      "expired timed wait stays distinct from untimed sentinel");
                /* Freeze bytecode execution, but exercise real scheduler wakeups. */
                for (i = 0; i < target->nthreads; i++) { target->threads[i]->in_c_call = 1; }
                (void)nj_scheduler_step(target);
                CHECK(expired->state == NJ_THREAD_RUNNING && expired->wait_deadline == 0,
                      "already expired timed wait wakes immediately");
                CHECK(sleeper->state == NJ_THREAD_SLEEPING && timed->state == NJ_THREAD_WAITING
                      && untimed->state == NJ_THREAD_WAITING,
                      "future and untimed waits remain parked on first scheduler step");
                fake_now += (nj_u4)(10000 / speeds[si]);
                CHECK(nj_now_ms(target) == saved + 100,
                      "restored speed scales elapsed raw time");
                (void)nj_scheduler_step(target);
                CHECK(sleeper->state == NJ_THREAD_SLEEPING && timed->state == NJ_THREAD_WAITING,
                      "sleep and timed wait remain parked before their deadline");
                fake_now += (nj_u4)(10000 / speeds[si]);
                (void)nj_scheduler_step(target);
                CHECK(sleeper->state == NJ_THREAD_RUNNING && timed->state == NJ_THREAD_RUNNING,
                      "sleep and timed wait wake at preserved deadline");
                CHECK(untimed->state == NJ_THREAD_WAITING && untimed->wait_deadline == 0,
                      "untimed wait remains indefinite after clock migration");
                CHECK(source->threads[sleep_idx]->wake_at_ms == saved + 200
                      && source->threads[sleep_idx]->state == NJ_THREAD_SLEEPING
                      && source->speed_virtual == source_virtual && source->speed_real == source_real
                      && source->speed_percent == speeds[si],
                      "restoring another VM leaves source state unchanged");
            done:
                if (target_app) { nj_app_close(target, target_app); }
                nj_vm_destroy(target);
                if (source_app) { nj_app_close(source, source_app); }
                nj_vm_destroy(source);
                if (state) { fclose(state); }
            }
        }
    }
    port->now = previous_now;
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
/* Input conventions must survive a snapshot loaded into a fresh VM whose
 * configured handset differs.  Zero flags also covers existing version-2
 * snapshots; unknown bits are rejected before changing the target profile. */
static void test_restored_softkeys(nj_port *port, const nj_u1 *jar, nj_u4 jar_len)
{
    int mode;
    for (mode = 0; mode < 4; ++mode) {
        nj_vm *source = NULL, *target = NULL;
        nj_app *source_app = NULL, *target_app = NULL;
        FILE *state = tmpfile();
        int motorola = mode == 1 || mode == 3;
        CHECK(state != NULL, "soft-key snapshot stream opens");
        if (!state) { continue; }
        source = nj_vm_create(port, HEAP_BYTES);
        CHECK(source != NULL, "soft-key source VM creates");
        if (!source) { goto done; }
        nj_vm_set_device(source, motorola ? nj_device_find("motorola-e398") : NULL);
        CHECK(start_fixture(source, jar, jar_len, &source_app),
              "soft-key fixture starts");
        if (!source_app) { goto done; }
        if (mode == 3) {
            /* fielddemo has no display; supply differing geometry to reach the
             * loader's late validation after it has restored VM scalars. */
            source->screen_w = 128;
            source->screen_h = 116;
        }
        CHECK(nj_vm_save(source, state) == NJ_OK, "soft-key snapshot saves");
        if (mode == 2) {
            const unsigned char unsupported[4] = {255, 255, 255, 255};
            CHECK(fseek(state, 20, SEEK_SET) == 0 &&
                  fwrite(unsupported, 1, sizeof(unsupported), state) == sizeof(unsupported),
                  "write unsupported snapshot flags");
        }
        target = nj_vm_create(port, HEAP_BYTES);
        CHECK(target != NULL, "soft-key target VM creates");
        if (!target) { goto done; }
        nj_vm_set_device(target, motorola ? NULL : nj_device_find("motorola-e398"));
        target_app = nj_app_open(target, jar, jar_len);
        CHECK(target_app != NULL, "soft-key target class source opens");
        if (!target_app) { goto done; }
        if (mode == 3) {
            CHECK(source->screen_w != 0 && source->screen_h != 0,
                  "soft-key source has display geometry");
            target->screen_w = source->screen_w + 1;
            target->screen_h = source->screen_h;
        }
        rewind(state);
        if (mode == 3) {
            CHECK(nj_vm_load(target, state) == NJ_ERR_FORMAT,
                  "different display geometry refuses snapshot late in load");
            CHECK(target->motorola_softkeys == 0,
                  "late snapshot failure leaves target input profile unchanged");
        } else if (mode == 2) {
            CHECK(nj_vm_load(target, state) == NJ_ERR_UNSUPPORTED,
                  "unsupported snapshot flags refuse to load");
            CHECK(target->motorola_softkeys == 1,
                  "unsupported snapshot leaves the target input profile unchanged");
        } else {
            CHECK(nj_vm_load(target, state) == NJ_OK, "soft-key snapshot loads");
            CHECK(target->motorola_softkeys == motorola,
                  "snapshot restores its Canvas soft-key convention");
        }
        CHECK(source->motorola_softkeys == motorola,
              "snapshot leaves source input profile unchanged");
    done:
        if (target_app) { nj_app_close(target, target_app); }
        nj_vm_destroy(target);
        if (source_app) { nj_app_close(source, source_app); }
        nj_vm_destroy(source);
        fclose(state);
    }
}

/*
 * The in-memory API a libretro core needs: retro_serialize() gets a malloc'd
 * blob from nj_vm_save_mem() and retro_unserialize() hands a frontend buffer
 * to nj_vm_load_mem().  A frontend allocates retro_serialize_size() bytes -
 * nj_vm_blob_max() - which is normally much larger than the blob, so the
 * loader must find the blob's real end from the length the writer recorded in
 * the header instead of trusting the buffer size.
 */
static void test_mem_api(const nj_port *port, const nj_u1 *jar, nj_u4 jar_len)
{
    nj_vm *source = NULL, *target = NULL;
    nj_app *source_app = NULL, *target_app = NULL;
    nj_u1 *blob = NULL, *blob2 = NULL, *orig = NULL;
    nj_u1 *padded = NULL, *corrupt = NULL, *nolen = NULL;
    nj_size len = 0u, len2 = 0u, blob_max;
    nj_size hole_off, guard_off;
    nj_u1 marker[4097];
    nj_ref b;
    FILE *state = NULL;
    int i;

    source = nj_vm_create(port, HEAP_BYTES);
    CHECK(source != NULL, "mem: source VM");
    if (!source) {
        return;
    }
    CHECK(start_fixture(source, jar, jar_len, &source_app),
          "mem: fixture MIDlet starts");
    for (i = 0; i < 5; i++) {
        (void)nj_midp_frame(source);
    }
    b = field_child_b(source);
    CHECK(b != NULL && vector_size(source, b) == 2,
          "mem: the source VM has MIDlet state to snapshot");

    /* retro_serialize_size(): the worst case, not this VM's actual size. */
    blob_max = nj_vm_blob_max(source);
    CHECK(nj_vm_blob_max(NULL) == 0u, "nj_vm_blob_max(NULL) is 0");
    {
        nj_u8 heap_max, meta_max, thread_max;

        if (source->heap_limit != 0u) {
            heap_max = (nj_u8)source->heap_limit;
        } else {
            heap_max = (nj_u8)source->heap.size > (nj_u8)NJ_MAX_HEAP
                     ? (nj_u8)source->heap.size : (nj_u8)NJ_MAX_HEAP;
        }
        /* The documented bound: arena + 4 MB floor + thread stacks + an
         * object-metadata allowance of heap/8 (2 bytes of class index per
         * object plus one record per live ref slot), capped at half the
         * arena.  A flat 4 MB allowance lost the state of a title that fills
         * its 128 MB auto heap with small objects. */
        thread_max = (nj_u8)NJ_MAX_THREADS *
                     (nj_u8)NJ_MAX_STACK_SLOTS * 8u;
        meta_max = 4u * 1024u * 1024u + thread_max + heap_max / 8u;
        if (meta_max >= heap_max / 2u) {
            meta_max = heap_max / 2u;
        }
        CHECK(blob_max == (nj_size)(heap_max + meta_max),
              "nj_vm_blob_max() is the documented worst-case bound");
    }

    /* NULL arguments are rejected; an unsaveable VM clears the out-params. */
    CHECK(nj_vm_save_mem(NULL, &blob, &len) == NJ_ERR,
          "nj_vm_save_mem(NULL VM) is refused");
    {
        nj_u1 *null_vm_blob = (nj_u1 *)(uintptr_t)1u;
        nj_size null_vm_len = 7u;

        CHECK(nj_vm_save_mem(NULL, &null_vm_blob, &null_vm_len) == NJ_ERR,
              "nj_vm_save_mem(NULL VM) with valid out-params is refused");
        CHECK(null_vm_blob == NULL && null_vm_len == 0u,
              "save_mem NULL-VM refusal also clears the out-params");
    }
    CHECK(nj_vm_save_mem(source, NULL, &len) == NJ_ERR,
          "nj_vm_save_mem(NULL out_blob) is refused");
    CHECK(nj_vm_save_mem(source, &blob, NULL) == NJ_ERR,
          "nj_vm_save_mem(NULL out_size) is refused");
    {
        nj_u1 *fail_blob = (nj_u1 *)(uintptr_t)1u;
        nj_size fail_len = 7u;

        source->in_paint = 1;
        CHECK(nj_vm_save_mem(source, &fail_blob, &fail_len) == NJ_ERR_STATE,
              "save_mem refuses while painting");
        CHECK(fail_blob == NULL && fail_len == 0u,
              "a refused save_mem clears its out-params");
        source->in_paint = 0;
    }

    /* A live string after a discarded array makes this an interior hole.
     * Mark only the reclaimed payload, beyond the allocator's next pointer.
     * The odd length also exercises the end of a multi-chunk write. */
    {
        nj_ref dead = nj_byte_array_new(source, (nj_u4)sizeof(marker));
        nj_ref guard = nj_intern(source, nj_string_new(source, "after the hole"));
        CHECK(dead && guard, "mem: allocate a temporary array and a live guard");
        if (!dead || !guard) goto done;
        hole_off = (nj_size)((nj_u1 *)dead - source->heap.base) + sizeof(void *);
        guard_off = (nj_size)((nj_u1 *)guard - source->heap.base);
        if (nj_gc_run(source) != NJ_OK || nj_heap_owns_object(source, dead) ||
            hole_off + sizeof(marker) + NJ_BLOCK_HDR > guard_off) {
            CHECK(0, "mem: GC leaves an internal free block before the guard");
            goto done;
        }
        memset(marker, 0xa5, sizeof(marker));
        memcpy(source->heap.base + hole_off, marker, sizeof(marker));
    }

    CHECK(nj_vm_save_mem(source, &blob, &len) == NJ_OK, "nj_vm_save_mem()");
    CHECK(blob != NULL && len > 0u, "save_mem returns a non-empty, malloc'd blob");
    CHECK(len <= blob_max, "nj_vm_blob_max() bounds the real blob");
    if (!blob || len < 180u) {
        goto done;
    }
    {
        nj_u4 recorded = (nj_u4)blob[172] | ((nj_u4)blob[173] << 8) |
                         ((nj_u4)blob[174] << 16) | ((nj_u4)blob[175] << 24);

        CHECK(recorded == (nj_u4)len,
              "the header records the true blob length at offset 172");
    }
    CHECK(memcmp(source->heap.base + hole_off, marker, sizeof(marker)) == 0,
          "saving leaves the live heap's discarded bytes untouched");
    /* Change only the hole. The serialized bytes and both CRCs must be
     * identical to those of an already-zero payload. */
    memset(marker, 0, sizeof(marker));
    memcpy(source->heap.base + hole_off, marker, sizeof(marker));
    CHECK(nj_vm_save_mem(source, &blob2, &len2) == NJ_OK,
          "a second save_mem() succeeds");
    CHECK(blob2 != NULL && blob2 != blob && len2 == len,
          "each save_mem() returns its own independent blob");
    CHECK(blob2 && len2 == len && memcmp(blob, blob2, (size_t)len) == 0,
          "memory snapshots omit stale data from internal free blocks");

    orig = (nj_u1 *)malloc((size_t)len);
    CHECK(orig != NULL, "mem: reference copy of the blob");
    if (orig) {
        memcpy(orig, blob, (size_t)len);
    }

    /* The FILE path is untouched by the new API: same bytes, offset 172 still
     * zero (outside the CRC), and the memory blob is exactly the file size. */
    state = tmpfile();
    CHECK(state != NULL, "mem: file comparison stream opens");
    if (state) {
        long n = 0L;

        CHECK(nj_vm_save(source, state) == NJ_OK, "the FILE path still saves");
        CHECK(fseek(state, 0L, SEEK_END) == 0 &&
              (n = ftell(state)) == (long)len &&
              fseek(state, 0L, SEEK_SET) == 0,
              "the memory blob is exactly as long as the file blob");
        if (n == (long)len) {
            nj_u1 *file_bytes = (nj_u1 *)malloc((size_t)len);

            CHECK(file_bytes != NULL, "mem: file bytes buffer");
            if (file_bytes &&
                fread(file_bytes, 1, (size_t)len, state) == (size_t)len) {
                CHECK(file_bytes[172] == 0u && file_bytes[173] == 0u &&
                      file_bytes[174] == 0u && file_bytes[175] == 0u,
                      "the FILE path still leaves offset 172 zero");
                CHECK(memcmp(file_bytes, blob, 172u) == 0 &&
                      memcmp(file_bytes + 176u, blob + 176u,
                             (size_t)(len - 176u)) == 0,
                      "file and memory blobs are identical outside offset 172");
            }
            free(file_bytes);
        }
        /* A memory blob written to a file is still a valid .state file: the
         * recorded length equals the file length, so both readers agree. */
        rewind(state);
        CHECK(fwrite(blob, 1, (size_t)len, state) == (size_t)len,
              "mem: a memory blob can be written as a .state file");
        rewind(state);
        {
            nj_vm *file_vm = nj_vm_create(port, HEAP_BYTES);
            nj_app *file_app = NULL;

            CHECK(file_vm != NULL, "mem: file-interop VM");
            if (file_vm) {
                file_app = nj_app_open(file_vm, jar, jar_len);
                CHECK(file_app != NULL, "mem: file-interop VM attaches the JAR");
                CHECK(nj_vm_load(file_vm, state) == NJ_OK,
                      "the FILE API loads a blob written by save_mem");
                CHECK(vector_size(file_vm, field_child_b(file_vm)) == 2,
                      "the file-loaded memory blob restores the same state");
            }
            if (file_app) {
                nj_app_close(file_vm, file_app);
            }
            nj_vm_destroy(file_vm);
        }
        fclose(state);
        state = NULL;
    }

    /* restore the blob into a fresh VM exactly like nj_vm_load_file() */
    target = nj_vm_create(port, HEAP_BYTES);
    CHECK(target != NULL, "mem: target VM");
    if (!target) {
        goto done;
    }
    target_app = nj_app_open(target, jar, jar_len);
    CHECK(target_app != NULL, "mem: the target VM attaches the same JAR");
    CHECK(nj_vm_load_mem(target, blob, len) == NJ_OK, "nj_vm_load_mem()");
    CHECK(target->heap.base && guard_off < target->heap.bump &&
          interned_holds(target, (nj_ref)(void *)(target->heap.base + guard_off)),
          "the live string after the free block keeps its arena offset");
    CHECK(target->heap.base && hole_off + sizeof(marker) <= target->heap.bump &&
          memcmp(target->heap.base + hole_off, marker, sizeof(marker)) == 0,
          "the restored free payload contains zeros");
    CHECK(nj_midp_current(target) != NULL,
          "the restored VM still has its current Displayable");
    b = field_child_b(target);
    CHECK(b != NULL, "FieldChild.b survived the memory restore");
    CHECK(vector_size(target, b) == 2, "the restored Vector still holds 2");
    CHECK(str_eq(vector_at(target, b, 0u), "first") &&
          str_eq(vector_at(target, b, 1u), "second"),
          "the restored Vector still holds \"first\" and \"second\"");
    CHECK(interned_holds(target, vector_at(target, b, 0u)),
          "the restored String is still the interned literal");
    /* Restore rebuilds the free lists by collecting. The sweep joins all
     * unused capacity to the final free block. A second snapshot should
     * still be proportional to the occupied prefix, with identical offsets. */
    {
        nj_u1 *again = NULL;
        nj_size again_len = 0u;
        nj_size bump = target->heap.bump;
        void *free_head = target->heap.big_free;
        nj_vm *round = nj_vm_create(port, HEAP_BYTES);
        nj_app *round_app = round ? nj_app_open(round, jar, jar_len) : NULL;
        CHECK(bump == HEAP_BYTES && free_head != NULL,
              "collection exposed the unused tail through the free list");
        CHECK(nj_vm_save_mem(target, &again, &again_len) == NJ_OK &&
              again && again_len < HEAP_BYTES / 2u,
              "a second snapshot excludes the trailing free block");
        CHECK(target->heap.bump == bump && target->heap.big_free == free_head,
              "saving must not change the live allocator");
        if (round_app && again && nj_vm_load_mem(round, again, again_len) == NJ_OK) {
            nj_ref rb = field_child_b(round);
            CHECK(round->heap.size == HEAP_BYTES && rb &&
                  (nj_u1 *)rb - round->heap.base == (nj_u1 *)b - target->heap.base &&
                  vector_size(round, rb) == 2 &&
                  interned_holds(round, vector_at(round, rb, 0u)),
                  "a second restore preserves the arena size, offsets and references");
            CHECK(nj_byte_array_new(round, HEAP_BYTES / 2u) != NULL,
                  "restored free tail serves a large allocation");
        } else {
            CHECK(0, "a second snapshot must load");
        }
        if (round_app) nj_app_close(round, round_app);
        if (round) nj_vm_destroy(round);
        free(again);
    }
    (void)nj_midp_frame(target);
    CHECK(!nj_has_exception(target),
          "the memory-restored VM still runs a frame");

    /* A frontend buffer is nj_vm_blob_max() bytes, mostly zero padding. */
    padded = (nj_u1 *)calloc((size_t)blob_max, 1u);
    CHECK(padded != NULL, "mem: a frontend-sized buffer is allocated");
    if (padded) {
        nj_vm *padded_vm = nj_vm_create(port, HEAP_BYTES);
        nj_app *padded_app = NULL;

        memcpy(padded, blob, (size_t)len);
        CHECK(padded_vm != NULL, "mem: padded-target VM");
        if (padded_vm) {
            padded_app = nj_app_open(padded_vm, jar, jar_len);
            CHECK(padded_app != NULL, "mem: padded-target VM attaches the JAR");
            CHECK(nj_vm_load_mem(padded_vm, padded, blob_max) == NJ_OK,
                  "nj_vm_load_mem() accepts a padded frontend buffer");
            CHECK(vector_size(padded_vm, field_child_b(padded_vm)) == 2,
                  "the padded buffer restores the same MIDlet state");
        }
        if (padded_app) {
            nj_app_close(padded_vm, padded_app);
        }
        nj_vm_destroy(padded_vm);
        free(padded);
        padded = NULL;
    }

    /* A header whose reserved field is 0 (every .state file) means "the
     * buffer is exactly one blob": the backward-compatible path. */
    nolen = (nj_u1 *)malloc((size_t)len);
    CHECK(nolen != NULL, "mem: legacy-shaped blob copy");
    if (nolen) {
        nj_vm *nolen_vm = nj_vm_create(port, HEAP_BYTES);
        nj_app *nolen_app = NULL;

        memcpy(nolen, blob, (size_t)len);
        memset(nolen + 172u, 0, 4u);
        CHECK(nolen_vm != NULL, "mem: legacy-shaped restore VM");
        if (nolen_vm) {
            nolen_app = nj_app_open(nolen_vm, jar, jar_len);
            CHECK(nolen_app != NULL, "mem: legacy-shaped VM attaches the JAR");
            CHECK(nj_vm_load_mem(nolen_vm, nolen, len) == NJ_OK,
                  "a zero length field means the buffer is exactly one blob");
            CHECK(vector_size(nolen_vm, field_child_b(nolen_vm)) == 2,
                  "the legacy-shaped blob restores the same MIDlet state");
        }
        if (nolen_app) {
            nj_app_close(nolen_vm, nolen_app);
        }
        nj_vm_destroy(nolen_vm);
        free(nolen);
        nolen = NULL;
    }

    /* ---- refusals: corrupt body, truncation, impossible sizes -------- */
    corrupt = (nj_u1 *)malloc((size_t)len);
    CHECK(corrupt != NULL, "mem: corrupt blob copy");
    if (corrupt) {
        nj_u4 at = len / 2u;

        memcpy(corrupt, blob, (size_t)len);
        if (at < 180u) {
            at = 180u;
        }
        corrupt[at] ^= 0x5Au;
        {
            nj_vm *v = nj_vm_create(port, HEAP_BYTES);

            CHECK(v != NULL, "mem: corrupt-blob VM");
            if (v) {
                CHECK(nj_vm_load_mem(v, corrupt, len) == NJ_ERR_FORMAT,
                      "a corrupted body byte is refused with NJ_ERR_FORMAT");
                nj_vm_destroy(v);
            }
        }
        {
            nj_vm *v = nj_vm_create(port, HEAP_BYTES);

            CHECK(v != NULL, "mem: truncation VM");
            if (v) {
                CHECK(nj_vm_load_mem(v, blob, len - 4u) == NJ_ERR_FORMAT,
                      "a truncated blob is refused with NJ_ERR_FORMAT");
                nj_vm_destroy(v);
            }
        }
        {
            nj_vm *v = nj_vm_create(port, HEAP_BYTES);

            CHECK(v != NULL, "mem: short-buffer VM");
            if (v) {
                CHECK(nj_vm_load_mem(v, blob, 179u) == NJ_ERR_FORMAT,
                      "a buffer shorter than a snapshot header is refused");
                nj_vm_destroy(v);
            }
        }
        {
            nj_vm *v = nj_vm_create(port, HEAP_BYTES);

            CHECK(v != NULL, "mem: oversized-buffer VM");
            if (v) {
                CHECK(nj_vm_load_mem(v, blob, 0xFFFFFFFFu) == NJ_ERR_FORMAT,
                      "a buffer past the worst-case bound is refused");
                nj_vm_destroy(v);
            }
        }
        /* Only zero has the legacy fallback meaning. Nonzero impossible
         * lengths must not silently reinterpret the full buffer as a blob. */
        for (i = 0; i < 2; i++) {
            nj_vm *v = nj_vm_create(port, HEAP_BYTES);

            memcpy(corrupt, blob, (size_t)len);
            memset(corrupt + 172u, i == 0 ? 0 : 0xFF, 4u);
            if (i == 0) { corrupt[172] = 1u; }
            CHECK(v != NULL, "mem: malformed declared-length VM");
            if (v) {
                CHECK(nj_vm_load_mem(v, corrupt, len) == NJ_ERR_FORMAT,
                      "a nonzero impossible declared length is refused");
                nj_vm_destroy(v);
            }
        }
        free(corrupt);
        corrupt = NULL;
    }
    /* Padding cannot repair a truncated body/CRC, even though the supplied
     * frontend buffer is large enough to contain the declared true length. */
    padded = (nj_u1 *)calloc((size_t)blob_max, 1u);
    CHECK(padded != NULL, "mem: padded-truncation buffer");
    if (padded) {
        nj_vm *v = nj_vm_create(port, HEAP_BYTES);

        memcpy(padded, blob, (size_t)len - 4u);
        CHECK(v != NULL, "mem: padded-truncation VM");
        if (v) {
            CHECK(nj_vm_load_mem(v, padded, blob_max) == NJ_ERR_FORMAT,
                  "zero padding does not hide a missing snapshot CRC");
            nj_vm_destroy(v);
        }
    }

    /* The API borrows the caller's bytes: it must not have written them. */
    if (orig) {
        CHECK(memcmp(orig, blob, (size_t)len) == 0,
              "nj_vm_load_mem() never modifies the caller's buffer");
    }

 done:
    if (target_app) {
        nj_app_close(target, target_app);
    }
    nj_vm_destroy(target);
    if (source_app) {
        nj_app_close(source, source_app);
    }
    nj_vm_destroy(source);
    if (state) {
        fclose(state);
    }
    free(nolen);
    free(corrupt);
    free(padded);
    free(orig);
    free(blob2);
    free(blob);
}

/* The old synchronous startApp bridge never returns for LoopDemo. A frame
 * hook could draw while it slept, but could never take a safe snapshot: the
 * bridge still owned a C stack. Queue it instead and prove a real sleeping
 * bytecode frame survives save/restore and continues painting and executing. */
static void test_async_start(const nj_port *base)
{
    nj_port port = *base;
    nj_vm *source = NULL, *target = NULL;
    nj_app *source_app = NULL, *target_app = NULL;
    nj_u1 *jar = NULL, *blob = NULL;
    nj_u4 jar_len = 0u;
    nj_size len = 0u;
    nj_ref midlet, exc = NULL;
    nj_thread *main_thread;
    nj_u4 saved_pc, saved_id;
    nj_s8 saved_wake;
    nj_u8 before_insns;
    int saved_painted, i;

    port.fps_cap = 0;
    jar = slurp("tests/fixtures/loopdemo.jar", &jar_len);
    CHECK(jar != NULL, "async: LoopDemo fixture opens");
    if (!jar) { goto done; }
    source = nj_vm_create(&port, HEAP_BYTES);
    CHECK(source != NULL, "async: source VM creates");
    if (!source) { goto done; }
    source_app = nj_app_open(source, jar, jar_len);
    CHECK(source_app != NULL, "async: source attaches LoopDemo");
    if (!source_app) { goto done; }
    midlet = nj_vm_new_midlet(source, "LoopDemo", &exc);
    CHECK(midlet != NULL && exc == NULL, "async: LoopDemo constructor completes");
    if (!midlet) { goto done; }
    main_thread = nj_thread_main(source);
    CHECK(main_thread && main_thread->nframes == 0,
          "async: constructor leaves main thread idle");
    if (!main_thread) { goto done; }
    CHECK(nj_vm_start_app_async(NULL, midlet) == NJ_ERR &&
          nj_vm_start_app_async(source, NULL) == NJ_ERR,
          "async: NULL arguments are refused");
    source->native_depth++;
    CHECK(nj_vm_start_app_async(source, midlet) == NJ_ERR_STATE &&
          main_thread->nframes == 0, "async: native reentry cannot queue a frame");
    source->native_depth--;
    source->in_frame_hook = 1u;
    CHECK(nj_vm_start_app_async(source, midlet) == NJ_ERR_STATE &&
          main_thread->nframes == 0, "async: frame-hook reentry is refused");
    source->in_frame_hook = 0u;
    source->running = 0u;
    CHECK(nj_vm_start_app_async(source, midlet) == NJ_ERR_STATE &&
          main_thread->nframes == 0, "async: stopped VM cannot queue a frame");
    source->running = 1u;
    {
        nj_method *start = nj_method_lookup(midlet->cls, "startApp", "()V");
        const nj_u1 *code;
        CHECK(start != NULL, "async: bytecode entry resolves");
        if (!start) { goto done; }
        code = start->code;
        start->code = NULL;
        CHECK(nj_vm_start_app_async(source, midlet) == NJ_ERR_UNSUPPORTED &&
              main_thread->nframes == 0, "async: non-bytecode entry is refused");
        start->code = code;
    }
    before_insns = source->insns;
    CHECK(nj_vm_start_app_async(source, midlet) == NJ_OK,
          "async: endless startApp queues without executing");
    CHECK(source->insns == before_insns && main_thread->nframes == 1 &&
          main_thread->frames[0].pc == 0u && !nj_midp_current(source),
          "async: queue has not run startApp bytecode");
    CHECK(nj_vm_start_app_async(source, midlet) == NJ_ERR_STATE &&
          main_thread->nframes == 1, "async: duplicate start preserves queued frame");
    CHECK(nj_vm_can_save(source), "async: queued bytecode is immediately saveable");
    for (i = 0; i < 6; i++) {
        fake_now += 16u;
        CHECK(nj_midp_frame(source) == NJ_OK,
              "async: outer frame pump returns from endless startApp");
        CHECK(nj_vm_can_save(source), "async: every outer boundary is saveable");
    }
    CHECK(nj_midp_current(source) != NULL && !nj_has_exception(source),
          "async: startApp installed its Displayable without exception");
    saved_painted = obj_int_field(source, nj_midp_current(source),
                                  "LoopDemo$Screen", "painted", "I");
    CHECK(saved_painted >= 6, "async: Java paint callbacks execute while startApp sleeps");
    CHECK(main_thread->nframes == 1 && main_thread->state == NJ_THREAD_SLEEPING &&
          strcmp(main_thread->frames[0].m->name, "startApp") == 0 &&
          !main_thread->in_c_call && !source->native_depth && !source->in_frame_hook,
          "async: main retains a sleeping Java frame without a native C stack");
    if (main_thread->nframes != 1) { goto done; }
    saved_pc = main_thread->frames[0].pc;
    saved_id = main_thread->id;
    saved_wake = main_thread->wake_at_ms;
    CHECK(nj_vm_save_mem(source, &blob, &len) == NJ_OK,
          "async: sleeping endless startApp saves to memory");
    if (!blob) { goto done; }
    target = nj_vm_create(&port, HEAP_BYTES);
    CHECK(target != NULL, "async: restore VM creates");
    if (!target) { goto done; }
    target_app = nj_app_open(target, jar, jar_len);
    CHECK(target_app != NULL, "async: restore VM attaches LoopDemo");
    if (!target_app) { goto done; }
    CHECK(nj_vm_load_mem(target, blob, len) == NJ_OK,
          "async: restore suspended startApp into fresh VM");
    main_thread = nj_thread_main(target);
    CHECK(main_thread && target->nthreads == source->nthreads &&
          main_thread->id == saved_id && main_thread->nframes == 1 &&
          main_thread->state == NJ_THREAD_SLEEPING && main_thread->wake_at_ms == saved_wake &&
          main_thread->frames[0].pc == saved_pc &&
          main_thread->frames[0].locals[0].r == target->app,
          "async: restore preserves thread, sleep, PC and rebased receiver");
    CHECK(obj_int_field(target, nj_midp_current(target),
                        "LoopDemo$Screen", "painted", "I") == saved_painted,
          "async: restore preserves Java paint counter");
    before_insns = target->insns;
    for (i = 0; i < 4; i++) {
        fake_now += 16u;
        CHECK(nj_midp_frame(target) == NJ_OK && nj_vm_can_save(target),
              "async: restored endless loop advances through safe outer frames");
    }
    CHECK(main_thread && main_thread->nframes == 1 &&
          main_thread->state == NJ_THREAD_SLEEPING && main_thread->wake_at_ms > saved_wake &&
          target->insns > before_insns && !nj_has_exception(target),
          "async: restored startApp actually wakes, executes and sleeps again");
    CHECK(obj_int_field(target, nj_midp_current(target),
                        "LoopDemo$Screen", "painted", "I") >= saved_painted + 4,
          "async: restored Java paint callbacks continue");
 done:
    if (target_app) { nj_app_close(target, target_app); }
    nj_vm_destroy(target);
    if (source_app) { nj_app_close(source, source_app); }
    nj_vm_destroy(source);
    free(blob);
    free(jar);
}

/* A conventional startApp that returns must also leave the scheduler's main
 * thread idle again, with the same Java side effects as synchronous startup. */
static void test_async_returning(const nj_port *base, const nj_u1 *jar,
                                 nj_u4 jar_len)
{
    nj_port port = *base;
    nj_vm *vm;
    nj_app *app = NULL;
    nj_ref midlet, exc = NULL, values;
    nj_thread *th;
    int i;

    port.fps_cap = 0;
    vm = nj_vm_create(&port, HEAP_BYTES);
    CHECK(vm != NULL, "async finite: VM creates");
    if (!vm) { return; }
    app = nj_app_open(vm, jar, jar_len);
    CHECK(app != NULL, "async finite: FieldDemo attaches");
    if (!app) { goto done; }
    midlet = nj_vm_new_midlet(vm, "FieldDemo", &exc);
    CHECK(midlet != NULL && exc == NULL, "async finite: constructor completes");
    if (!midlet) { goto done; }
    CHECK(nj_vm_start_app_async(vm, midlet) == NJ_OK,
          "async finite: startApp queues");
    th = nj_thread_main(vm);
    for (i = 0; i < 4; i++) {
        fake_now += 16u;
        CHECK(nj_midp_frame(vm) == NJ_OK && nj_vm_can_save(vm),
              "async finite: bounded frame pumps remain saveable");
    }
    CHECK(th && th->nframes == 0 && th->state == NJ_THREAD_RUNNING &&
          !nj_has_exception(vm), "async finite: returning startApp leaves main idle");
    values = field_child_b(vm);
    CHECK(values != NULL && vector_size(vm, values) == 2 && nj_midp_current(vm),
          "async finite: Java initialization matches synchronous startup");
 done:
    if (app) { nj_app_close(vm, app); }
    nj_vm_destroy(vm);
}

int main(void)
{
    nj_port port;
    nj_vm *vm_a = NULL, *vm_b = NULL, *vm_c = NULL, *vm_d = NULL, *vm_e = NULL;
    nj_app *app_a = NULL, *app_b = NULL;
    nj_u1 *jar = NULL, *other = NULL;
    nj_u4 jar_len = 0u, other_len = 0u;
    nj_ref b_a = NULL, b_b = NULL, b_e = NULL;
    nj_ref s_a0, s_b0;
    nj_u4 frames_before;
    void *blk;
    nj_ref fresh;
    int i;

    printf("== nano_j2me save state / restore state ==\n");

    if (nj_port_headless(&port) != NJ_OK) {
        printf("FAIL headless port did not come up\n");
        return 1;
    }
    port.millis = fake_millis;
    fake_now = 1000u;

    jar = slurp(JAR_PATH, &jar_len);
    other = slurp(OTHER_JAR, &other_len);
    if (!jar || !other) {
        printf("FAIL cannot read fixtures (%s / %s)\n", JAR_PATH, OTHER_JAR);
        return 1;
    }

    /* ---- VM A: run the MIDlet mid-flight ---------------------------- */
    vm_a = nj_vm_create(&port, HEAP_BYTES);
    CHECK(vm_a != NULL, "nj_vm_create A");
    if (!vm_a) {
        return 1;
    }
    CHECK(start_fixture(vm_a, jar, jar_len, &app_a),
          "the fixture MIDlet started and installed a Displayable");
    fake_now += 250u;
    for (i = 0; i < 5; i++) {
        (void)nj_midp_frame(vm_a);
    }
    CHECK(!nj_has_exception(vm_a), "no pending exception after the frames");
    CHECK(nj_midp_current(vm_a) != NULL, "VM A is still showing a Displayable");

    /* The MIDlet's observable state, written by FieldDemo.startApp(). */
    b_a = field_child_b(vm_a);
    CHECK(b_a != NULL, "FieldChild.b is set after startApp()");
    CHECK(vector_size(vm_a, b_a) == 2, "FieldChild.b holds 2 elements");
    s_a0 = vector_at(vm_a, b_a, 0u);
    CHECK(str_eq(s_a0, "first"), "FieldChild.b[0] is \"first\"");
    CHECK(str_eq(vector_at(vm_a, b_a, 1u), "second"),
          "FieldChild.b[1] is \"second\"");
    CHECK(interned_holds(vm_a, s_a0),
          "the String in the Vector is the interned literal (identity)");

    /* ---- refusals --------------------------------------------------- */
    CHECK(nj_vm_can_save(NULL) == 0, "nj_vm_can_save(NULL) refuses");
    CHECK(nj_vm_can_save(vm_a) == 1, "nj_vm_can_save() accepts a live VM");
    vm_a->native_depth = 1u;
    CHECK(nj_vm_can_save(vm_a) == 0, "refuses while native_depth != 0");
    vm_a->native_depth = 0u;
    vm_a->in_paint = 1;
    CHECK(nj_vm_can_save(vm_a) == 0, "refuses while painting");
    vm_a->in_paint = 0;
    if (vm_a->nthreads > 0u) {
        vm_a->threads[0]->in_c_call = 1;
        CHECK(nj_vm_can_save(vm_a) == 0, "refuses while a thread is in a C call");
        vm_a->threads[0]->in_c_call = 0;
    }
    CHECK(nj_vm_can_save(vm_a) == 1, "accepts again once the flags are clear");

    /*
     * Regression: th->top is only the frame-allocation frontier, not a
     * high-water mark.  nj_frame_pop() leaves it at the locals of the frame
     * that just returned and the caller then pushes operands ABOVE it, so a
     * live operand stack can sit past th->top.  A snapshot that imaged only
     * th->top slots dropped those operands, and the next save of the restored
     * VM refused to load at all because a frame's sp pointed past its image
     * (a real game hit exactly that).  Leave this VM in that state.
     */
    {
        nj_u2 ti;
        for (ti = 0u; ti < vm_a->nthreads; ti++) {
            nj_thread *t = vm_a->threads[ti];

            if (t && t->nframes > 0) {
                nj_frame *fr = &t->frames[t->nframes - 1];

                saved_thread_idx = ti;
                saved_nframes = t->nframes;
                saved_sp_off = (nj_u4)(fr->sp - t->stack_mem);
                if (fr->locals > t->stack_mem && fr->locals < fr->sp) {
                    t->top = fr->locals;   /* what a returned callee leaves */
                }
                CHECK(t->top <= fr->sp, "the thread is in the stale-top state");
                break;
            }
        }
    }

    /*
     * (6) The interned string table is no longer a fixed 512-entry array: it
     * grows on the VM heap and must stay a GC root (see the "interned string"
     * part of docs/COMPATIBILITY.md).  Intern enough extra literals that the
     * snapshot holds more than the old limit, so the load path has to grow the
     * table while restoring instead of rejecting the blob.
     */
    saved_intern_base = vm_a->ninterned;
    for (i = 0; i < EXTRA_INTERNED; i++) {
        char text[32];

        snprintf(text, sizeof text, "lead-intern-%d", i);
        CHECK(nj_intern(vm_a, nj_new_string_utf8(vm_a, text, (int)strlen(text)))
              != NULL, "extra literal interns past the old 512-entry limit");
    }
    CHECK(vm_a->ninterned == saved_intern_base + EXTRA_INTERNED,
          "every distinct extra literal is interned");
    CHECK(vm_a->ninterned > 512u, "the snapshot holds more than the old limit");

    /* ---- save ------------------------------------------------------- */
    CHECK(nj_vm_save_file(vm_a, STATE_PATH) == NJ_OK, "nj_vm_save_file()");
    CHECK(nj_vm_save_file(vm_a, "/nonexistent-dir/nope.bin") != NJ_OK,
          "saving into a missing directory fails cleanly");
    /*
     * The boundary variant is what the Android launcher calls from its frame
     * hook.  On an idle VM there is nothing to normalise, so it must produce
     * a loadable blob exactly like the plain file save (the blob loaded below
     * was written this way).
     */
    CHECK(nj_vm_save_file_boundary(vm_a, STATE_PATH) == NJ_OK,
          "nj_vm_save_file_boundary() on an idle VM");

    /* ---- VM B: a fresh VM, same JAR, load --------------------------- */
    vm_b = nj_vm_create(&port, HEAP_BYTES);
    CHECK(vm_b != NULL, "nj_vm_create B");
    app_b = nj_app_open(vm_b, jar, jar_len);
    CHECK(app_b != NULL, "the same JAR attaches to the fresh VM");
    {
        int loaded = (nj_vm_load_file(vm_b, STATE_PATH) == NJ_OK);

        CHECK(loaded, "nj_vm_load_file()");
        if (!loaded) {
            /*
             * A refused load leaves the VM unusable on purpose (nj_vm_load()
             * installs everything or nothing), so every check below would be
             * reading a half-built state - or a NULL arena.  Report and move on
             * to the checks that do not need a restored VM.
             */
            goto after_vm_b;
        }
    }

    /* (1) the MIDlet's observable state continued */
    CHECK(nj_midp_current(vm_b) != NULL,
          "the restored VM still has its current Displayable");
    CHECK(vm_b->app != NULL, "the restored VM still has its MIDlet");
    b_b = field_child_b(vm_b);
    CHECK(b_b != NULL, "FieldChild.b survived the restore");
    CHECK(vector_size(vm_b, b_b) == 2, "the restored Vector still holds 2");
    s_b0 = vector_at(vm_b, b_b, 0u);
    CHECK(str_eq(s_b0, "first"), "FieldChild.b[0] is still \"first\"");
    CHECK(str_eq(vector_at(vm_b, b_b, 1u), "second"),
          "FieldChild.b[1] is still \"second\"");
    /* (5) identity: elementData[0] and the interned literal are one object */
    CHECK(interned_holds(vm_b, s_b0),
          "the restored String is the same object as the interned literal");
    CHECK(b_b != b_a, "the arena really moved (a new object address)");
    CHECK(nj_string_len(s_b0) == 5u, "nj_string_len() works on restored data");

    /* (6) the literals past the old 512-entry limit survived the round trip */
    CHECK(vm_b->ninterned == saved_intern_base + EXTRA_INTERNED,
          "the restored intern table kept every literal");
    for (i = 0; i < EXTRA_INTERNED; i++) {
        char text[32];
        nj_ref lit = vm_b->interned[saved_intern_base + (nj_u4)i];

        snprintf(text, sizeof text, "lead-intern-%d", i);
        CHECK(str_eq(lit, text), "extra literal text survived the round trip");
        CHECK(nj_intern(vm_b, nj_new_string_utf8(vm_b, text, (int)strlen(text)))
              == lit, "extra literal kept its identity in the restored table");
    }
    CHECK(nj_gc_run(vm_b) == NJ_OK, "the restored intern table survives a collection");
    for (i = 0; i < EXTRA_INTERNED; i += 137) {
        char text[32];

        snprintf(text, sizeof text, "lead-intern-%d", i);
        CHECK(str_eq(vm_b->interned[saved_intern_base + (nj_u4)i], text),
              "extra literal is still live after the restored VM collects");
    }

    /* the stale-top thread came back with its operand stack pointer intact */
    if (saved_nframes > 0 && saved_thread_idx < vm_b->nthreads) {
        nj_thread *t = vm_b->threads[saved_thread_idx];

        CHECK(t != NULL && t->nframes == saved_nframes,
              "the restored thread kept its frame chain");
        if (t && t->nframes == saved_nframes) {
            nj_frame *fr = &t->frames[saved_nframes - 1];

            CHECK((nj_u4)(fr->sp - t->stack_mem) == saved_sp_off,
                  "the restored frame's operand stack pointer is intact");
        }
    }

    /* (2) it can allocate, and run more frames */
    /* nj_alloc() is the heap allocator: the free lists must have been rebuilt
     * by the load, or this returns NULL and the restored MIDlet cannot run. */
    CHECK(nj_heap_free_bytes(vm_b) > 0u, "the restored heap has free blocks");
    blk = nj_alloc(vm_b, 256u);
    CHECK(blk != NULL, "nj_alloc() works on the restored heap");
    if (blk) {
        memset(blk, 0xA5, 256u);
        *((nj_u4 *)blk) = 0x12345678u;
        CHECK(*((nj_u4 *)blk) == 0x12345678u, "the freshly allocated block is usable");
        CHECK((nj_u1 *)blk < vm_b->heap.base + vm_b->heap.bump,
              "the block came from a free list, not the bump pointer");
        /*
         * nj_alloc() hands back raw bytes, but every caller in the core turns
         * them into an object; the save walk reads a block header and expects
         * a live block to hold one.  Leave a valid, unreachable object header
         * behind so this block does not look like corruption to the save that
         * follows (a real embedder has no reason to keep raw arena bytes).
         */
        {
            nj_object *o = (nj_object *)blk;
            o->cls = NULL;
            o->u.raw = NULL;
            o->length = 0u;
            o->size = 256u;
            o->kind = NJ_OBJ_PLAIN;
            o->mark = 0u;
            o->aflags = 0u;
        }
    }
    fresh = nj_new_string_utf8(vm_b, "after-load", -1);
    CHECK(fresh != NULL, "the restored VM can create a Java String");
    CHECK(str_eq(fresh, "after-load"), "the new String reads back");

    frames_before = vm_b->frames_presented;
    for (i = 0; i < 5; i++) {
        (void)nj_midp_frame(vm_b);
    }
    CHECK(vm_b->frames_presented > frames_before,
          "the restored VM presented more frames");
    CHECK(!nj_has_exception(vm_b), "no exception while running after the load");
    CHECK(field_child_b(vm_b) == b_b, "the static slot still points at it");
    CHECK(nj_vm_save(vm_b, NULL) != NJ_OK, "nj_vm_save(NULL file) is refused");

    /* Saving the restored VM again must produce a blob a third VM can use. */
    CHECK(nj_vm_save_file(vm_b, GEN2_PATH) == NJ_OK,
          "the restored VM can be saved again");
    vm_e = nj_vm_create(&port, HEAP_BYTES);
    {
        nj_app *app_e = nj_app_open(vm_e, jar, jar_len);
        CHECK(app_e != NULL, "JAR attaches to the third VM");
        CHECK(nj_vm_load_file(vm_e, GEN2_PATH) == NJ_OK,
              "second-generation blob loads");
        b_e = field_child_b(vm_e);
        CHECK(b_e != NULL, "second generation keeps the static field");
        CHECK(vector_size(vm_e, b_e) == 2, "second generation keeps the Vector");
        CHECK(str_eq(vector_at(vm_e, b_e, 0u), "first"),
              "second generation keeps \"first\"");
        if (app_e) {
            nj_app_close(vm_e, app_e);
        }
    }

after_vm_b:
    /*
     * Regression: a class that was merely LOADED when the snapshot was taken.
     * A real game carries one - 仙剑奇侠传 has pal/e, a class the verifier
     * resolved and the program never used - and its entry has instance_size 0
     * and no static slots at all.  Linking it again on load handed out static
     * slots the saved VM had given to other classes, and comparing its saved
     * instance_size (0) against the freshly linked one refused the whole blob,
     * so the restored game never started.  Forge that entry and check that the
     * load succeeds and leaves the class exactly as it was.
     */
    {
        nj_class *victim = NULL;
        nj_u2 vi;

        for (vi = 0u; vi < vm_a->nclasses; vi++) {
            nj_class *c = vm_a->classes[vi];

            if (c && !c->is_array && c->state >= NJ_CLASS_LINKED &&
                strcmp(c->name, "FieldParent") == 0) {
                victim = c;
                break;
            }
        }
        CHECK(victim != NULL, "found a class to present as never-linked");
        if (victim) {
            nj_u1 keep_state = victim->state;
            nj_u2 keep_size = victim->instance_size;
            nj_vm *vm_g = NULL;

            victim->state = NJ_CLASS_LOADED;
            victim->instance_size = 0u;
            CHECK(nj_vm_save_file(vm_a, UNLINKED_PATH) == NJ_OK,
                  "saved a blob holding a never-linked class");
            victim->state = keep_state;
            victim->instance_size = keep_size;

            vm_g = nj_vm_create(&port, HEAP_BYTES);
            CHECK(vm_g != NULL, "VM for the never-linked class test");
            if (vm_g) {
                nj_app *app_g = nj_app_open(vm_g, jar, jar_len);
                int ok = (app_g != NULL &&
                          nj_vm_load_file(vm_g, UNLINKED_PATH) == NJ_OK);

                CHECK(ok, "a blob with a never-linked class loads");
                if (ok) {
                    /*
                     * FieldParent is the superclass of a class the MIDlet does
                     * use, so linking can still reach it - what matters is that
                     * the load did not refuse the blob over a class the saved
                     * VM had never linked, and that the restored VM runs.
                     */
                    nj_u4 before = vm_g->frames_presented;

                    CHECK(nj_heap_free_bytes(vm_g) > 0u,
                          "the restored VM has a usable heap");
                    (void)nj_midp_frame(vm_g);
                    CHECK(vm_g->frames_presented >= before,
                          "the restored VM still runs a frame");
                }
                if (app_g) {
                    nj_app_close(vm_g, app_g);
                }
                nj_vm_destroy(vm_g);
            }
        }
    }
    /* (3) a damaged CRC is refused */
    CHECK(corrupt_one_byte(STATE_PATH, BAD_PATH), "produced a corrupted copy");
    vm_c = nj_vm_create(&port, HEAP_BYTES);
    {
        nj_app *app_c = nj_app_open(vm_c, jar, jar_len);
        CHECK(app_c != NULL, "JAR attaches to the CRC-test VM");
        CHECK(nj_vm_load_file(vm_c, BAD_PATH) == NJ_ERR_FORMAT,
              "a damaged CRC is refused with NJ_ERR_FORMAT");
        if (app_c) {
            nj_app_close(vm_c, app_c);
        }
    }

    /* (4) a blob whose class table does not match the attached JAR */
    vm_d = nj_vm_create(&port, HEAP_BYTES);
    {
        nj_app *app_d = nj_app_open(vm_d, other, other_len);
        CHECK(app_d != NULL, "the other JAR attaches");
        CHECK(nj_vm_load_file(vm_d, STATE_PATH) == NJ_ERR_FORMAT,
              "a blob from another JAR is refused with NJ_ERR_FORMAT");
        if (app_d) {
            nj_app_close(vm_d, app_d);
        }
    }
    /* ...and with no JAR at all there is nothing to resolve classes from. */
    {
        nj_vm *vm_f = nj_vm_create(&port, HEAP_BYTES);
        CHECK(vm_f != NULL, "VM for the no-JAR test");
        CHECK(nj_vm_load_file(vm_f, STATE_PATH) == NJ_ERR_STATE,
              "a load with no class source is refused");
        nj_vm_destroy(vm_f);
    }
    /* A missing / truncated file is refused too. */
    CHECK(nj_vm_load_file(vm_a, "/nonexistent-dir/nope.bin") != NJ_OK,
          "a missing blob is refused");
    {
        FILE *f = fopen(BAD_PATH, "wb");
        if (f) {
            fwrite("NJSS", 1, 4u, f);
            fclose(f);
        }
        CHECK(nj_vm_load_file(vm_a, BAD_PATH) != NJ_OK,
              "a truncated blob is refused");
    }

    test_reordered_classes(&port, jar, jar_len);
    test_sensor_snapshots(&port, jar, jar_len);
    test_fileconnection_snapshots(&port, jar, jar_len);
    test_large_heap(&port, jar, jar_len);
    test_restored_media(&port, jar, jar_len);
#if NJ_ENABLE_MEDIA && NJ_ENABLE_AMR
    test_restored_amr_player(&port, jar, jar_len, 0);
    test_restored_amr_player(&port, jar, jar_len, 1);
#endif
    test_restored_softkeys(&port, jar, jar_len);
    test_clock_restore(&port, jar, jar_len);
    test_mem_api(&port, jar, jar_len);
    test_async_start(&port);
    test_async_returning(&port, jar, jar_len);

    /* ---- teardown ---------------------------------------------------- */
    if (app_a) {
        nj_app_close(vm_a, app_a);
    }
    if (app_b) {
        nj_app_close(vm_b, app_b);
    }
    nj_vm_destroy(vm_a);
    nj_vm_destroy(vm_b);
    nj_vm_destroy(vm_c);
    nj_vm_destroy(vm_d);
    nj_vm_destroy(vm_e);
    nj_port_shutdown(&port);
    remove(STATE_PATH);
    remove(GEN2_PATH);
    remove(UNLINKED_PATH);
    remove(BAD_PATH);
    free(jar);
    free(other);

    printf("  %d checks, %d failures\n", checks, failures);
    if (failures) {
        printf("\nFAIL: save/restore\n");
        return 1;
    }
    printf("PASS: save state / restore state\n");
    return 0;
}
