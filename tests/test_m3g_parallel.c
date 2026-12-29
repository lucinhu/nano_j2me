/* Reuse public-API geometry/state fixtures; compare every color/depth byte
 * against the serial renderer with a genuinely concurrent second CPU. */
#define main m3g_targets_fixture_main
#include "test_m3g_targets.c"
#undef main
#include <pthread.h>

typedef struct { void (*work)(void *, nj_u4); void *context; } fork_job;
static unsigned fork_count;
static void *other_half(void *pointer)
{
    fork_job *job = pointer;
    job->work(job->context, 1u);
    return NULL;
}
static void fork_join(void *ud, void (*work)(void *, nj_u4), void *context, nj_u4 count)
{
    pthread_t thread;
    fork_job job = {work, context};
    (void)ud;
    CHECK(count == 2u);
    CHECK(pthread_create(&thread, NULL, other_half, &job) == 0);
    work(context, 0u);
    CHECK(pthread_join(thread, NULL) == 0);
    ++fork_count;
}
/* The same perspective quad takes the generic short-strip path and,
 * with twenty degenerate leading indices, the long-strip transform.
 * Check both ordinary coverage and near/far crossings, including depth. */
static void perspective_case(int format)
{
    target t;
    nj_value a[2];
    init(&t, format);
    nj_ref indices = nj_root(t.vm, nj_int_array_new(t.vm, 24));
    nj_ref lengths = nj_root(t.vm, nj_int_array_new(t.vm, 1));
    nj_ref padded = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
    nj_ref plain = nj_root(t.vm, t.ib);
    CHECK(indices && lengths && padded && plain);
    ((nj_s4 *)nj_array_data(lengths))[0] = 24;
    for (int i = 0; i < 4; ++i)
        ((nj_s4 *)nj_array_data(indices))[20 + i] = i;
    a[0].r = indices;
    a[1].r = lengths;
    CHECK(nj_call_special(t.vm, padded, C("TriangleStripArray"), "<init>",
                          "([I[I)V", a, NULL) == NJ_OK);
    viewport(&t, 13, 27, 107, 91);
    size_t bytes = (size_t)t.surface.stride * H;
    void *pixels = malloc(bytes), *keys = malloc(W * H * sizeof(nj_s4));
    CHECK(pixels && keys);
    for (int clipped = 0; clipped <= 1; ++clipped) {
        nj_s2 *p = (nj_s2 *)nj_array_data(t.positions);
        p[2] = clipped ? -1 : -5;
        p[11] = clipped ? -23 : -7;
        t.ib = plain;
        clear(&t);
        nj_u8 before = t.vm->tris;
        render(&t);
        CHECK(t.vm->tris > before);
        memcpy(pixels, t.surface.pixels, bytes);
        memcpy(keys, depth(&t), W * H * sizeof(nj_s4));
        t.ib = padded;
        clear(&t);
        render(&t);
        CHECK(memcmp(pixels, t.surface.pixels, bytes) == 0);
        CHECK(memcmp(keys, depth(&t), W * H * sizeof(nj_s4)) == 0);
        guards(&t);
    }
    free(keys);
    free(pixels);
    destroy(&t);
}
/* Repeat overlapping, sloped, translucent strips across a full batch
 * and a short tail. Each half must observe the original primitive order. */
static void batch_case(int format)
{
    enum { N = 19 };
    target t;
    nj_value a[2];
    init(&t, format);
    nj_ref indices = nj_root(t.vm, nj_int_array_new(t.vm, N * 4));
    nj_ref lengths = nj_root(t.vm, nj_int_array_new(t.vm, N));
    CHECK(indices && lengths);
    for (int i = 0; i < N; ++i) {
        ((nj_s4 *)nj_array_data(lengths))[i] = 4;
        for (int j = 0; j < 4; ++j)
            ((nj_s4 *)nj_array_data(indices))[4*i+j] = (i & 1) ? 3 - j : j;
    }
    t.ib = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
    a[0].r = indices;
    a[1].r = lengths;
    CHECK(nj_call_special(t.vm, t.ib, C("TriangleStripArray"), "<init>",
                          "([I[I)V", a, NULL) == NJ_OK);
    ((nj_s2 *)nj_array_data(t.positions))[2] = -7;
    ((nj_s2 *)nj_array_data(t.positions))[11] = -5;
    texture(&t, 0x51c43210u, 0x802893cau);
    integer(&t, t.cm, C("CompositingMode"), "setBlending", "(I)V", 64);
    integer(&t, t.cm, C("CompositingMode"), "setDepthTestEnable", "(Z)V", 0);
    /* The full batch forks at both heights. Its six-triangle tail
     * covers too few rows at the shorter height, but benefits from the medium
     * batch split at full height. Compare both with the serial image. */
    for (int tall = 0; tall <= 1; ++tall) {
        viewport(&t, 31, 47, 83, tall ? 71 : 58);
        clear(&t);
        unsigned before = fork_count;
        nj_u8 tris = t.vm->tris;
        render(&t);
        CHECK(t.vm->tris - tris == 2*N);
        if (test_parallel_for) CHECK(fork_count - before == 1u + (unsigned)tall);
        guards(&t);
        CHECK(fwrite(t.surface.pixels, t.surface.stride, H, capture) == H);
        CHECK(fwrite(depth(&t), sizeof(nj_s4), W*H, capture) == W*H);
    }
    destroy(&t);
}

/* Enough triangles to enter the batch path, but far too little visible work
 * to justify a cross-core handoff. Ten tiny strips (20 triangles) cover only
 * a few hundred pixels in total. */
static void tiny_batch_case(int format)
{
    enum { N = 10 };
    target t;
    nj_value a[2];
    init(&t, format);
    nj_ref indices = nj_root(t.vm, nj_int_array_new(t.vm, N * 4));
    nj_ref lengths = nj_root(t.vm, nj_int_array_new(t.vm, N));
    CHECK(indices && lengths);
    for (int i = 0; i < N; ++i) {
        ((nj_s4 *)nj_array_data(lengths))[i] = 4;
        for (int j = 0; j < 4; ++j)
            ((nj_s4 *)nj_array_data(indices))[4*i+j] = (i & 1) ? 3 - j : j;
    }
    t.ib = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
    a[0].r = indices;
    a[1].r = lengths;
    CHECK(nj_call_special(t.vm, t.ib, C("TriangleStripArray"), "<init>",
                          "([I[I)V", a, NULL) == NJ_OK);
    {
        static const nj_s2 tiny[12] = {-2, -2, -4, 2, -2, -4,
                                       -2, 2, -4, 2, 2, -4};
        memcpy(nj_array_data(t.positions), tiny, sizeof tiny);
    }
    texture(&t, 0x51c43210u, 0x802893cau);
    integer(&t, t.cm, C("CompositingMode"), "setBlending", "(I)V", 64);
    integer(&t, t.cm, C("CompositingMode"), "setDepthTestEnable", "(Z)V", 0);
    viewport(&t, 31, 47, 83, 71);
    clear(&t);
    unsigned before = fork_count;
    nj_u8 tris = t.vm->tris;
    render(&t);
    CHECK(t.vm->tris - tris == 2*N);
    if (test_parallel_for) CHECK(fork_count == before);
    guards(&t);
    CHECK(fwrite(t.surface.pixels, t.surface.stride, H, capture) == H);
    CHECK(fwrite(depth(&t), sizeof(nj_s4), W*H, capture) == W*H);
    destroy(&t);
}

/* Below the usual pixel threshold, a split is only useful when it
 * distributes setup work. Compare separated strips with overlapping ones. */
static void small_rows_case(void)
{
    enum { N = 32 };
    target t;
    nj_value a[3];
    init(&t, NJ_PIXFMT_RGB565);
    a[0].i = 0; a[1].r = NULL;
    call(&t, t.app, C("Appearance"), "setTexture", "(IL" C("Texture2D") ";)V", a);
    nj_ref vertices = nj_root(t.vm, nj_object_new(t.vm, C("VertexArray")));
    nj_ref data = nj_root(t.vm, nj_array_new(t.vm, "S", 18));
    nj_ref indices = nj_root(t.vm, nj_int_array_new(t.vm, N * 3));
    nj_ref lengths = nj_root(t.vm, nj_int_array_new(t.vm, N));
    CHECK(vertices && data && indices && lengths);
    const nj_s2 xyz[] = {-3,-5,-8, -1,-5,-9, -3,-3,-7,
                         -3, 5,-8, -3, 3,-7, -1, 5,-9};
    memcpy(nj_array_data(data), xyz, sizeof xyz);
    a[0].i = 6; a[1].i = 3; a[2].i = 2;
    CHECK(nj_call_special(t.vm, vertices, C("VertexArray"), "<init>", "(III)V", a, NULL) == NJ_OK);
    a[0].i = 0; a[1].i = 6; a[2].r = data;
    call(&t, vertices, C("VertexArray"), "set", "(II[S)V", a);
    t.vb = make(&t, C("VertexBuffer"));
    a[0].r = vertices; a[1].f = .5f; a[2].r = NULL;
    call(&t, t.vb, C("VertexBuffer"), "setPositions", "(L" C("VertexArray") ";F[F)V", a);
    viewport(&t, 0, 0, 128, 128);
    for (int separated = 0; separated <= 1; ++separated) {
        for (int i = 0; i < N; ++i) {
            ((nj_s4 *)nj_array_data(lengths))[i] = 3;
            for (int j = 0; j < 3; ++j)
                ((nj_s4 *)nj_array_data(indices))[3*i+j] = j + 3 * (i & separated);
        }
        t.ib = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
        a[0].r = indices; a[1].r = lengths;
        CHECK(nj_call_special(t.vm, t.ib, C("TriangleStripArray"), "<init>", "([I[I)V", a, NULL) == NJ_OK);
        clear(&t);
        unsigned before = fork_count;
        nj_u8 tris = t.vm->tris;
        render(&t);
        CHECK(t.vm->tris == tris + N);
        if (test_parallel_for) CHECK(fork_count == before + (unsigned)separated);
        guards(&t);
        CHECK(fwrite(t.surface.pixels, t.surface.stride, H, capture) == H);
        CHECK(fwrite(depth(&t), sizeof(nj_s4), W*H, capture) == W*H);
    }
    destroy(&t);
}

/* All four indices have the same low four bits. The second and third
 * lookups must not overwrite the vertices pinned by earlier lookups. */
static void cache_collision(void)
{
    target t;
    nj_value a[3];
    init(&t, NJ_PIXFMT_ARGB8888);
    /* Remove the original four-element texture array from this comparison. */
    a[0].i = 0; a[1].r = NULL;
    call(&t, t.app, C("Appearance"), "setTexture", "(IL" C("Texture2D") ";)V", a);
    clear(&t);
    render(&t);
    size_t size = (size_t)t.surface.stride * H;
    void *reference = malloc(size), *keys = malloc(sizeof(nj_s4) * W * H);
    CHECK(reference && keys);
    memcpy(reference, t.surface.pixels, size);
    memcpy(keys, depth(&t), sizeof(nj_s4) * W * H);

    nj_ref vertices = nj_root(t.vm, nj_object_new(t.vm, C("VertexArray")));
    nj_ref data = nj_root(t.vm, nj_array_new(t.vm, "S", 49 * 3));
    nj_ref indices = nj_root(t.vm, nj_int_array_new(t.vm, 4));
    CHECK(vertices && data && indices);
    for (int i = 0; i < 4; ++i) {
        ((nj_s4 *)nj_array_data(indices))[i] = i * 16;
        memcpy((nj_s2 *)nj_array_data(data) + 48*i,
               (nj_s2 *)nj_array_data(t.positions) + 3*i, sizeof(nj_s2)*3);
    }
    a[0].i = 49; a[1].i = 3; a[2].i = 2;
    CHECK(nj_call_special(t.vm, vertices, C("VertexArray"), "<init>", "(III)V", a, NULL) == NJ_OK);
    a[0].i = 0; a[1].i = 49; a[2].r = data;
    call(&t, vertices, C("VertexArray"), "set", "(II[S)V", a);
    t.vb = nj_root(t.vm, nj_object_new(t.vm, C("VertexBuffer")));
    CHECK(nj_call_special(t.vm, t.vb, C("VertexBuffer"), "<init>", "()V", NULL, NULL) == NJ_OK);
    a[0].r = vertices; a[1].f = .5f; a[2].r = NULL;
    call(&t, t.vb, C("VertexBuffer"), "setPositions", "(L" C("VertexArray") ";F[F)V", a);
    t.ib = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
    a[0].r = indices; a[1].r = t.lengths;
    CHECK(nj_call_special(t.vm, t.ib, C("TriangleStripArray"), "<init>", "([I[I)V", a, NULL) == NJ_OK);
    clear(&t);
    nj_u8 before = t.vm->tris;
    render(&t);
    CHECK(t.vm->tris == before + 2);
    CHECK(memcmp(reference, t.surface.pixels, size) == 0);
    CHECK(memcmp(keys, depth(&t), sizeof(nj_s4) * W * H) == 0);
    /* Restart a strip using degenerate windows. The first valid triangle
     * starts at an odd offset, so the cached tail has even winding. Keep
     * all four vertices colliding in the same direct-mapped cache slot. */
    {
        static const nj_s4 restart[] = {0, 16, 16, 0, 0, 0, 32, 16, 48};
        nj_ref sequence = nj_root(t.vm, nj_int_array_new(t.vm, 9));
        nj_ref lengths = nj_root(t.vm, nj_int_array_new(t.vm, 1));
        CHECK(sequence && lengths);
        memcpy(nj_array_data(sequence), restart, sizeof(restart));
        ((nj_s4 *)nj_array_data(lengths))[0] = 9;
        t.ib = nj_root(t.vm, nj_object_new(t.vm, C("TriangleStripArray")));
        a[0].r = sequence; a[1].r = lengths;
        CHECK(nj_call_special(t.vm, t.ib, C("TriangleStripArray"), "<init>",
                              "([I[I)V", a, NULL) == NJ_OK);
        clear(&t);
        before = t.vm->tris;
        render(&t);
        CHECK(t.vm->tris == before + 2);
        CHECK(memcmp(reference, t.surface.pixels, size) == 0);
        CHECK(memcmp(keys, depth(&t), sizeof(nj_s4) * W * H) == 0);
    }
    free(reference);
    free(keys);
    destroy(&t);
}

/* Each horizontal edge has a single view-space z. The projected depth
 * changes between scanlines and must stay constant across both triangles
 * on a row, including where the two worker bands meet. */
static void row_depth_case(void)
{
    target t;
    init(&t, NJ_PIXFMT_RGB565);
    nj_s2 *p = nj_array_data(t.positions);
    p[2] = p[5] = -6;
    clear(&t);
    render(&t);
    nj_s4 *keys = depth(&t);
    for (int y = H / 4; y < 3 * H / 4; ++y) {
        nj_s4 key = keys[y * W + W / 2];
        CHECK(key > 0);
        if (y > H / 4) CHECK(key != keys[(y - 1) * W + W / 2]);
        for (int x = W / 4; x < 3 * W / 4; ++x)
            CHECK(keys[y * W + x] == key);
    }
    guards(&t);
    CHECK(fwrite(t.surface.pixels, t.surface.stride, H, capture) == H);
    CHECK(fwrite(keys, sizeof(*keys), W * H, capture) == W * H);
    /* Occlude everything except one interior pixel. Both a depth tie
     * and a clear key must survive, with all other pixels untouched. */
    int hole = (H / 2) * W + W / 4;
    nj_s4 saved_key = keys[hole];
    nj_u4 saved_pixel = pixel(&t, W / 4, H / 2);
    CHECK(saved_pixel != 0xff000000u);
    for (int pass = 0; pass < 2; ++pass) {
        fill(&t, 0xff000000u);
        for (int i = 0; i < W * H; ++i) keys[i] = 16777216;
        keys[hole] = pass ? 0 : saved_key;
        render(&t);
        for (int i = 0; i < W * H; ++i) {
            CHECK(keys[i] == (i == hole ? saved_key : 16777216));
            CHECK(pixel(&t, i % W, i / W) == (i == hole ? saved_pixel : 0xff000000u));
        }
        guards(&t);
    }
    destroy(&t);
}

static void run_cases(FILE *file)
{
    capture = file;
    cache_collision();
    small_rows_case();
    row_depth_case();
    clamped_no_depth();
    perspective_case(NJ_PIXFMT_RGB565);
    perspective_case(NJ_PIXFMT_RGB888);
    perspective_case(NJ_PIXFMT_ARGB8888);
    batch_case(NJ_PIXFMT_RGB565);
    batch_case(NJ_PIXFMT_RGB888);
    batch_case(NJ_PIXFMT_ARGB8888);
    tiny_batch_case(NJ_PIXFMT_RGB565);
    tiny_batch_case(NJ_PIXFMT_RGB888);
    tiny_batch_case(NJ_PIXFMT_ARGB8888);
    cases(NJ_PIXFMT_RGB565);
    cases(NJ_PIXFMT_RGB888);
    cases(NJ_PIXFMT_ARGB8888);
    CHECK(fflush(file) == 0);
    rewind(file);
}
static void feedback_is_serial(void)
{
    target t;
    nj_value a[5];
    nj_ref image, pixels, texture_object, backing;
    init(&t, NJ_PIXFMT_ARGB8888);
    image = nj_root(t.vm, nj_object_new(t.vm, C("Image2D")));
    a[0].i=100; a[1].i=W; a[2].i=H;
    CHECK(nj_call_special(t.vm, image, C("Image2D"), "<init>", "(III)V", a, NULL)==NJ_OK);
    pixels = nj_root(t.vm, nj_array_new(t.vm, "B", W*H*4u));
    CHECK(pixels);
    memset(nj_array_data(pixels), 0x7f, W*H*4u);
    a[0].i=0; a[1].i=0; a[2].i=W; a[3].i=H; a[4].r=pixels;
    call(&t, image, C("Image2D"), "set", "(IIII[B)V", a);
    texture_object = nj_root(t.vm, nj_object_new(t.vm, C("Texture2D")));
    a[0].r=image;
    CHECK(nj_call_special(t.vm, texture_object, C("Texture2D"), "<init>",
                         "(L" C("Image2D") ";)V", a, NULL)==NJ_OK);
    a[0].i=0; a[1].r=texture_object;
    call(&t, t.app, C("Appearance"), "setTexture", "(IL" C("Texture2D") ";)V", a);
    backing = nj_rget(t.vm, image, nj_field_lookup(t.vm,C("Image2D"),"_nj_pixels","[B",0));
    CHECK(backing);
    t.surface.pixels=nj_array_data(backing); t.surface.stride=W*4;
    t.vm->screen=t.surface;
    unsigned before=fork_count;
    render(&t);
    CHECK(fork_count==before);
    destroy(&t);
}
int main(void)
{
    FILE *serial = tmpfile(), *concurrent = tmpfile();
    unsigned char a[8192], b[8192];
    size_t na, nb, total = 0;
    CHECK(serial && concurrent);
    run_cases(serial);
    test_parallel_for = fork_join;
    run_cases(concurrent);
    do {
        na = fread(a, 1, sizeof a, serial);
        nb = fread(b, 1, sizeof b, concurrent);
        CHECK(na == nb && memcmp(a, b, na) == 0);
        total += na;
    } while (na);
    CHECK(fork_count > 0);
    feedback_is_serial();
    CHECK(fclose(serial) == 0 && fclose(concurrent) == 0);
    capture = NULL;
    printf("PASS M3G concurrent equivalence: %u forks, %zu color/depth bytes\n",
           fork_count, total);
    return 0;
}
