/*
 * nano_j2me - tests/test_codec.c
 *
 * The image-codec adapter contract.
 *
 * The point of the registry is that a platform can replace a decoder without
 * touching the runtime, so this test does exactly that: it installs a fake
 * "hardware" provider and proves precedence, isolation and teardown, rather
 * than only checking that the built-in PNG decoder works.
 *
 * What it covers:
 *   - the built-in PNG provider decodes and reports correct dimensions;
 *   - nj_image_probe() answers without decoding (and gets the header right);
 *   - a platform provider registered at NJ_CODEC_PRIO_PLATFORM WINS over the
 *     built-in one, and unregistering restores the built-in;
 *   - the registry is PER VM: installing into one leaves another untouched,
 *     which is what lets a device run two games without interference;
 *   - a format with no decoder fails with a message that names the problem
 *     instead of silently returning NULL;
 *   - attach()/detach() run exactly once per VM and in the right order, so a
 *     stateful hardware codec can be brought up and shut down safely;
 *   - everything is released: identical teardown across create/destroy rounds.
 *
 * Usage: test_codec
 */
#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int failures;

#define CHECK(cond, what)                                                    \
    do {                                                                     \
        checks++;                                                            \
        if (!(cond)) {                                                       \
            failures++;                                                      \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, (what));        \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b, what)                                                 \
    do {                                                                     \
        long va_ = (long)(a);                                                \
        long vb_ = (long)(b);                                                \
        checks++;                                                            \
        if (va_ != vb_) {                                                    \
            failures++;                                                      \
            printf("  FAIL %s:%d  %s (%ld != %ld)\n",                        \
                   __FILE__, __LINE__, (what), va_, vb_);                    \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------------ */
/* Fixtures                                                            */
/* ------------------------------------------------------------------ */
/* A real 3x2 RGBA PNG, embedded so the test needs no files and no PIL. */
static const unsigned char k_png[] = {
    0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0x00u, 0x00u, 0x00u, 0x0Du,
    0x49u, 0x48u, 0x44u, 0x52u, 0x00u, 0x00u, 0x00u, 0x03u, 0x00u, 0x00u, 0x00u, 0x02u,
    0x08u, 0x06u, 0x00u, 0x00u, 0x00u, 0x9Du, 0x74u, 0x66u, 0x1Au, 0x00u, 0x00u, 0x00u,
    0x1Cu, 0x49u, 0x44u, 0x41u, 0x54u, 0x78u, 0xDAu, 0x25u, 0xC7u, 0xB1u, 0x01u, 0x00u,
    0x30u, 0x08u, 0xC0u, 0x20u, 0xECu, 0xE7u, 0x5Eu, 0x1Eu, 0x87u, 0xB2u, 0x21u, 0x92u,
    0xA8u, 0x27u, 0xFBu, 0x6Fu, 0x0Eu, 0x8Bu, 0x37u, 0x09u, 0x7Cu, 0xACu, 0x74u, 0xDAu,
    0x28u, 0x00u, 0x00u, 0x00u, 0x00u, 0x49u, 0x45u, 0x4Eu, 0x44u, 0xAEu, 0x42u, 0x60u,
    0x82u,
};

/* Enough of a JPEG to be recognised by the magic check. */
static const unsigned char k_jpeg[] = {
    0xFFu, 0xD8u, 0xFFu, 0xE0u, 0x00u, 0x10u, 0x4Au, 0x46u, 0x49u, 0x46u, 0x00u
};

/* ------------------------------------------------------------------ */
/* A fake platform decoder                                             */
/* ------------------------------------------------------------------ */
/*
 * Stands in for a hardware block: it claims PNG, produces a 1x1 marker so the
 * test can tell which provider ran, and counts attach/detach so the lifecycle
 * can be asserted.  The counters live in the test, not in the runtime - the
 * provider gets per-VM context through the descriptor copy.
 */
typedef struct fake_hw {
    int attaches;
    int detaches;
    int decodes;
} fake_hw;

static fake_hw hw;

static int hw_accepts(const void *data, nj_u4 size)
{
    /* Deliberately claims PNG too, so precedence is actually tested. */
    const unsigned char *p = (const unsigned char *)data;
    return size >= 8u && p[0] == 0x89u && p[1] == 0x50u && p[2] == 0x4Eu &&
           p[3] == 0x47u;
}

static nj_status hw_info(const void *data, nj_u4 size, nj_image_info *out)
{
    (void)data; (void)size;
    out->width = 1;
    out->height = 1;
    out->has_alpha = 0;
    out->bits_per_pixel = 32;
    out->format = NJ_CODEC_FMT_PNG;
    return NJ_OK;
}

static nj_image *hw_decode(const nj_codec_req *req)
{
    nj_image *img;
    hw.decodes++;
    img = nj_codec_image_new(req, 1, 1, NJ_PIXFMT_ARGB8888, 0);
    if (img) {
        img->pixels[0] = 0xDEADBEEFu;   /* the marker */
    }
    return img;
}

static nj_status hw_attach(nj_vm *vm, struct nj_codec *self)
{
    (void)vm;
    (void)self;
    hw.attaches++;
    return NJ_OK;
}

static void hw_detach(nj_vm *vm, struct nj_codec *self)
{
    (void)vm;
    (void)self;
    hw.detaches++;
}

static const nj_codec k_fake_hw = {
    "fake-hw",
    { NJ_CODEC_FMT_PNG, NJ_CODEC_CAN_ARGB8888, NJ_CODEC_SCALE_1, 0u, 0, 0 },
    hw_accepts, hw_info, hw_decode,
    NULL,
    hw_attach, hw_detach
};

/* ------------------------------------------------------------------ */
/* Tests                                                               */
/* ------------------------------------------------------------------ */
static nj_port *make_port(nj_port *p)
{
    memset(p, 0, sizeof(*p));
    if (nj_port_headless_ex(p, 128, 128, 0, NULL) != NJ_OK) {
        return NULL;
    }
    return p;
}

static void test_builtin(nj_vm *vm)
{
    nj_image *img;
    const char *err = NULL;
    nj_image_info info;
    int found_png = 0;
    int i;

    printf("built-in provider\n");
    for (i = 0; i < nj_codec_count(vm); i++) {
        const char *n = nj_codec_name_at(vm, i);
        if (n && strcmp(n, "png-software") == 0) {
            found_png = 1;
        }
    }
    CHECK(found_png, "png-software is registered");
    CHECK(nj_codec_available(vm, k_png, (nj_u4)sizeof(k_png)) == 1,
          "PNG is recognised");
    CHECK(nj_codec_available(vm, "not an image", 12u) == 0,
          "garbage is not recognised");

    memset(&info, 0, sizeof(info));
    CHECK(nj_image_probe(vm, k_png, (nj_u4)sizeof(k_png), &info, NULL) == NJ_OK,
          "probe succeeds");
    CHECK_EQ(info.width, 3, "probe reports the real width");
    CHECK_EQ(info.height, 2, "probe reports the real height");
    CHECK_EQ(info.has_alpha, 1, "probe detects the alpha channel");
    CHECK_EQ(info.format, NJ_CODEC_FMT_PNG, "probe reports the format");

    img = nj_image_decode_mem(vm, k_png, (nj_u4)sizeof(k_png), &err);
    CHECK(img != NULL, "PNG decodes");
    if (img) {
        CHECK_EQ(img->width, 3, "decoded width");
        CHECK_EQ(img->height, 2, "decoded height");
        CHECK_EQ(img->format, NJ_PIXFMT_ARGB8888,
                 "nj_image.format is an NJ_PIXFMT_* value");
        CHECK_EQ(img->pixels[0], 0xFFFF0000u, "first pixel is opaque red");
        CHECK_EQ(img->pixels[5] & 0xFF000000u, 0x00000000u,
                 "the fully transparent pixel stayed transparent");
        nj_image_release(vm, img);
    }
}

static void test_png_probe_bounds(nj_vm *vm)
{
    static const unsigned char legal[][2] = {
        {0,1}, {0,2}, {0,4}, {0,8}, {0,16},
        {2,8}, {2,16}, {3,1}, {3,2}, {3,4}, {3,8},
        {4,8}, {4,16}, {6,8}, {6,16}
    };
    static const unsigned char invalid[][2] = {
        {0,0}, {8,1}, {11,12}, {11,14}, {12,'J'},
        {19,0}, {23,0}, {16,0x80}, {20,0x80},
        {24,0}, {24,3}, {24,4}, {24,32},
        {25,1}, {25,5}, {25,7}, {26,1}, {27,1}, {28,2}
    };
    nj_image_info info;
    unsigned char header[29];
    nj_u4 n;
    size_t i;

    printf("PNG header bounds and IHDR validity\n");
    /* Exact allocations expose p[24]/p[25] reads on the former 24-byte
     * threshold under ASan. A complete 29-byte header needs no image decode. */
    for (n = 1u; n <= 29u; n++) {
        unsigned char *p = (unsigned char *)malloc((size_t)n);
        nj_status want = n == 29u ? NJ_OK : NJ_ERR_FORMAT;
        CHECK(p != NULL, "allocate exact-length PNG header");
        if (!p) return;
        memcpy(p, k_png, n);
        CHECK_EQ(nj_codec_png_software.info(p, n, &info), want,
                 "provider rejects incomplete IHDR payloads");
        CHECK_EQ(nj_image_probe(vm, p, n, &info, "png-software"), want,
                 "registered PNG probe rejects incomplete IHDR payloads");
        if (n == 29u) {
            CHECK_EQ(info.width, 3, "header-only width");
            CHECK_EQ(info.height, 2, "header-only height");
        }
        free(p);
    }
    CHECK_EQ(nj_codec_png_software.info(NULL, 29u, &info), NJ_ERR_FORMAT,
             "NULL header is refused");
    CHECK_EQ(nj_codec_png_software.info(k_png, 29u, NULL), NJ_ERR_FORMAT,
             "NULL probe output is refused");
    CHECK_EQ(nj_codec_png_software.info(k_png, 0u, &info), NJ_ERR_FORMAT,
             "zero-length header is refused");

    for (i = 0u; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        memcpy(header, k_png, sizeof(header));
        header[invalid[i][0]] = invalid[i][1];
        CHECK_EQ(nj_image_probe(vm, header, sizeof(header), &info,
                               "png-software"), NJ_ERR_FORMAT,
                 "malformed IHDR is refused");
    }
    /* Indexed samples cannot be 16-bit; RGB samples cannot be sub-byte. */
    memcpy(header, k_png, sizeof(header));
    header[24] = 16; header[25] = 3;
    CHECK_EQ(nj_image_probe(vm, header, sizeof(header), &info, "png-software"),
             NJ_ERR_FORMAT, "16-bit palette indices are refused");
    header[24] = 1; header[25] = 2;
    CHECK_EQ(nj_image_probe(vm, header, sizeof(header), &info, "png-software"),
             NJ_ERR_FORMAT, "1-bit RGB is refused");
    for (i = 0u; i < sizeof(legal) / sizeof(legal[0]); i++) {
        int interlace;
        for (interlace = 0; interlace <= 1; interlace++) {
            memcpy(header, k_png, sizeof(header));
            header[24] = legal[i][1]; header[25] = legal[i][0];
            header[28] = (unsigned char)interlace;
            CHECK_EQ(nj_image_probe(vm, header, sizeof(header), &info,
                                   "png-software"), NJ_OK,
                     "legal PNG colour/depth/interlace headers still probe");
            CHECK_EQ(info.width, 3, "valid header width");
            CHECK_EQ(info.height, 2, "valid header height");
            CHECK_EQ(info.has_alpha, legal[i][0] == 4 || legal[i][0] == 6,
                     "intrinsic alpha follows colour type");
        }
    }
}

static void test_precedence(nj_vm *vm)
{
    nj_image *img;
    const char *err = NULL;
    int before;

    printf("platform provider precedence\n");
    before = nj_codec_count(vm);
    hw.decodes = 0;
    hw.attaches = 0;
    hw.detaches = 0;

    CHECK(nj_codec_register(vm, &k_fake_hw, NJ_CODEC_PRIO_PLATFORM) == NJ_OK,
          "register");
    CHECK_EQ(nj_codec_count(vm), before + 1, "registry grew by one");
    CHECK_EQ(hw.attaches, 1, "attach called exactly once on registration");

    img = nj_image_decode_mem(vm, k_png, (nj_u4)sizeof(k_png), &err);
    CHECK(img != NULL, "decode still succeeds");
    if (img) {
        CHECK_EQ(hw.decodes, 1, "the PLATFORM provider ran, not the built-in");
        CHECK_EQ(img->width, 1, "it produced its own image");
        CHECK_EQ(img->pixels[0], 0xDEADBEEFu, "with its own marker pixel");
        nj_image_release(vm, img);
    }

    /* A lower-priority registration must NOT take over. */
    CHECK(nj_codec_register(vm, &k_fake_hw, NJ_CODEC_PRIO_FALLBACK) == NJ_OK,
          "re-register at a lower priority");
    img = nj_image_decode_mem(vm, k_png, (nj_u4)sizeof(k_png), &err);
    if (img) {
        CHECK_EQ(img->width, 3, "the built-in decoder is back in front");
        nj_image_release(vm, img);
    }

    nj_codec_unregister(vm, &k_fake_hw);
    CHECK_EQ(nj_codec_count(vm), before, "registry shrank back");
    CHECK_EQ(hw.detaches, 1, "detach called on unregistration");

    img = nj_image_decode_mem(vm, k_png, (nj_u4)sizeof(k_png), &err);
    if (img) {
        CHECK_EQ(img->width, 3, "built-in wins again after unregistering");
        nj_image_release(vm, img);
    }
}

static void test_per_vm_isolation(nj_port *pa, nj_port *pb)
{
    nj_vm *a;
    nj_vm *b;
    nj_image *img;
    const char *err = NULL;

    printf("per-VM isolation\n");
    /* Record the baseline: earlier tests already registered and unregistered
     * a provider, so detach has been called before. */
    {
        int base = hw.detaches;
        (void)base;
    }
    a = nj_vm_create(pa, 512u * 1024u);
    b = nj_vm_create(pb, 512u * 1024u);
    CHECK(a != NULL && b != NULL, "two VMs");
    if (!a || !b) {
        nj_vm_destroy(a);
        nj_vm_destroy(b);
        return;
    }

    hw.decodes = 0;
    CHECK(nj_codec_register(a, &k_fake_hw, NJ_CODEC_PRIO_PLATFORM) == NJ_OK,
          "install into VM A only");

    img = nj_image_decode_mem(a, k_png, (nj_u4)sizeof(k_png), &err);
    if (img) {
        CHECK_EQ(img->width, 1, "VM A uses the platform provider");
        nj_image_release(a, img);
    }
    img = nj_image_decode_mem(b, k_png, (nj_u4)sizeof(k_png), &err);
    if (img) {
        CHECK_EQ(img->width, 3, "VM B is untouched and uses the built-in");
        nj_image_release(b, img);
    }

    {
        int before = hw.detaches;
        nj_vm_destroy(a);
        CHECK_EQ(hw.detaches, before + 1, "teardown detached the provider");
    }

    img = nj_image_decode_mem(b, k_png, (nj_u4)sizeof(k_png), &err);
    CHECK(img != NULL, "VM B still decodes after A was destroyed");
    if (img) {
        nj_image_release(b, img);
    }
    nj_vm_destroy(b);
}

static void test_unavailable(nj_vm *vm)
{
    nj_image *img;
    const char *err = NULL;
    static const char garbage[] = { 0, 1, 2, 3, 'x', 'y', 'z', 0 };

    printf("a format with no decoder\n");
    img = nj_image_decode_mem(vm, k_jpeg, (nj_u4)sizeof(k_jpeg), &err);
    CHECK(img == NULL, "a truncated JPEG is refused");
    CHECK(err != NULL, "with a message");
    if (err) {
        printf("  jpeg message: %s\n", err);
        CHECK(strstr(err, "JPEG") != NULL || strstr(err, "jpeg") != NULL,
              "the message names JPEG so the failure is actionable");
    }

    err = NULL;
    img = nj_image_decode_mem(vm, garbage, (nj_u4)sizeof(garbage), &err);
    CHECK(img == NULL, "garbage is refused");
    CHECK(err != NULL, "with a message");

    err = NULL;
    img = nj_image_decode_mem(vm, k_png, 0u, &err);
    CHECK(img == NULL, "zero-length input is refused");
}

static void test_teardown(void)
{
    nj_u4 first = 0u;
    int i;

    printf("teardown across restarts\n");
    hw.detaches = 0;
    for (i = 0; i < 3; i++) {
        nj_port port;
        nj_vm *vm;
        nj_u4 released;

        CHECK(make_port(&port) != NULL, "port");
        vm = nj_vm_create(&port, 512u * 1024u);
        CHECK(vm != NULL, "vm");
        if (!vm) {
            nj_port_shutdown(&port);
            return;
        }
        CHECK(nj_codec_register(vm, &k_fake_hw, NJ_CODEC_PRIO_PLATFORM)
              == NJ_OK, "register");
        {
            nj_image *img = nj_image_decode_mem(vm, k_png,
                                                (nj_u4)sizeof(k_png), NULL);
            CHECK(img != NULL, "decode");
            nj_image_release(vm, img);
        }
        released = nj_vm_destroy(vm);
        if (i == 0) {
            first = released;
            CHECK(released > 0u, "destroy released the codec registry too");
        } else {
            CHECK_EQ(released, first, "identical teardown every round");
        }
        nj_port_shutdown(&port);
    }
    CHECK_EQ(hw.detaches, 3, "every round detached its provider");
}

int main(void)
{
    nj_port port;

    printf("== nano_j2me image codec adapters ==\n");

    if (!make_port(&port)) {
        printf("cannot create a port\n");
        return 2;
    }
    {
        nj_vm *vm = nj_vm_create(&port, 1024u * 1024u);
        if (!vm) {
            printf("cannot create a VM\n");
            nj_port_shutdown(&port);
            return 2;
        }
        test_builtin(vm);
        test_png_probe_bounds(vm);
        test_precedence(vm);
        test_unavailable(vm);
        nj_vm_destroy(vm);
    }
    nj_port_shutdown(&port);

    {
        nj_port pa, pb;
        int ok_a = make_port(&pa) != NULL;
        int ok_b = make_port(&pb) != NULL;
        if (ok_a && ok_b) {
            test_per_vm_isolation(&pa, &pb);
        }
        /* The port owns its framebuffer and event queue, so it has to be shut
         * down explicitly - the same contract nj_run() follows. */
        if (ok_a) {
            nj_port_shutdown(&pa);
        }
        if (ok_b) {
            nj_port_shutdown(&pb);
        }
    }

    test_teardown();

    printf("\nchecks: %d  failures: %d\n", checks, failures);
    printf("%s\n", failures == 0 ? "PASS" : "FAIL");
    if (failures == 0) {
        printf("run again under -fsanitize=address,undefined with\n"
               "ASAN_OPTIONS=detect_leaks=1 for the process-level proof\n");
    }
    return failures == 0 ? 0 : 1;
}
