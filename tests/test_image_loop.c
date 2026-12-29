/* Exercise the compact interpreter directly, including builds where the
 * normal dispatch loop is threaded. No JDK or external game is required. */
#include "nj_internal.h"
#include "nj_midp.h"
#include "nj2me/nj_port_headless.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nj_interp_loop.h"

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)

#if NJ_ENABLE_HOT_FIELDS
static nj_cpentry *link_slot(nj_vm *vm, nj_class *owner, unsigned index, void *member,
                             nj_class *receiver)
{
    unsigned slot = nj_cp_key_hash(owner, index) & (vm->cp_cache_size - 1u);
    while (vm->cp_cache[slot].used) slot = (slot + 1u) & (vm->cp_cache_size - 1u);
    nj_cpentry *e = &vm->cp_cache[slot];
    e->used = 1;
    e->cls = owner;
    e->cp_index = index;
    e->kind = receiver ? NJ_LINK_METHOD_INST : NJ_LINK_FIELD_INST;
    e->target = member;
    e->recv_cls = receiver;
    e->ic_target = receiver ? member : NULL;
    return e;
}

static void check_pixels(nj_vm *vm)
{
    /* aload_0.image, fill from ldc_w; then local Image, mask from ldc. */
    static const nj_u1 fill[] = {
        0x1b,0x2a,0xb4,0,1,0xb6,0,2,0x2a,0xb4,0,1,0xb6,0,3,0x68,0xa2,0,18,
        0x2a,0xb4,0,4,0x1b,0x13,0,5,0x4f,0x84,1,1,0xa7,0xff,0xe1
    };
    static const nj_u1 local_fill[] = {
        0x1d,0x2b,0xb6,0,2,0x2b,0xb6,0,3,0x68,0xa2,0,17,0x2a,0xb4,0,4,0x1d,
        0x12,5,0x4f,0x84,3,1,0xa7,0xff,0xe8
    };
    static const nj_u1 mask[] = {
        0x1d,0x2b,0xb6,0,2,0x2b,0xb6,0,3,0x68,0xa2,0,24,0x2a,0xb4,0,4,0x1d,
        0x2a,0xb4,0,4,0x1d,0x2e,0x12,5,0x7e,0x4f,0x84,3,1,0xa7,0xff,0xe1
    };
    static const nj_u1 data[] = {0, 0x87, 0xa3, 0x54, 0xfe};
    nj_u4 info[6] = {0, 0, 0, 0, 0, 16u | NJ_CP_INTEGER};
    nj_class owner = {0};
    nj_field image = {0}, array = {0};
    nj_method method = {0}, width, height;
    nj_value values[16] = {{0}};
    nj_frame frame = {0};
    nj_thread *th = calloc(1, sizeof(*th));
    nj_ref img = nj_root(vm, nj_midp_image_new(vm, 5, 3, 0));
    nj_ref arr = nj_root(vm, nj_new_array(vm, NULL, 12, NJ_ARRAY_T_INT));
    nj_ref self;
    nj_cpentry *site;
    nj_u4 pc = 0;
    nj_u8 calls = vm->native_calls;
    CHECK(th && img && arr && vm->cp_cache_size >= 16u);
    owner.state = NJ_CLASS_READY;
    owner.data = data;
    owner.data_len = sizeof(data);
    owner.cp_info = info;
    owner.cp_count = 6;
    owner.instance_size = sizeof(nj_object) + 2 * sizeof(nj_ref);
    self = nj_root(vm, nj_new_instance(vm, &owner));
    CHECK(self);
    image.owner = array.owner = &owner;
    image.ptype = array.ptype = NJ_PT_OBJECT;
    image.offset = sizeof(nj_object);
    array.offset = sizeof(nj_object) + sizeof(nj_ref);
    nj_field_write_ref(vm, self, &image, img);
    nj_field_write_ref(vm, self, &array, arr);
    CHECK(nj_method_lookup(img->cls, "getWidth", "()I"));
    CHECK(nj_method_lookup(img->cls, "getHeight", "()I"));
    width = *nj_method_lookup(img->cls, "getWidth", "()I");
    height = *nj_method_lookup(img->cls, "getHeight", "()I");
    width.native = nj_native_find(vm, NJ_C_IMAGE, width.name, width.desc);
    height.native = nj_native_find(vm, NJ_C_IMAGE, height.name, height.desc);
    link_slot(vm, &owner, 1, &image, NULL);
    site = link_slot(vm, &owner, 2, &width, img->cls);
    link_slot(vm, &owner, 3, &height, img->cls);
    link_slot(vm, &owner, 4, &array, NULL);
    method.owner = &owner;
    method.code = fill;
    method.code_len = sizeof(fill);
    method.max_stack = method.max_locals = 4;
    frame.m = &method;
    frame.locals = values;
    frame.stack = values + 4;
    th->stack_end = values + 16;
    values[0].r = self;
    values[1].i = -1;
    CHECK(!nj_run_loop(vm, th, &frame, 31, &pc, 32));
    values[1].i = 0;
    CHECK(!nj_run_loop(vm, th, &frame, 31, &pc, 15));
    CHECK(nj_run_loop(vm, th, &frame, 31, &pc, 81) == 80);
    CHECK(!pc && values[1].i == 5 && vm->native_calls == calls + 10);
    CHECK(nj_array_get_int(arr, 4) == (nj_s4)0x87a354feu && !nj_array_get_int(arr, 5));
    /* The 13th write must return to Java to report the bounds failure. */
    CHECK(nj_run_loop(vm, th, &frame, 31, &pc, 1024) == 7u * 16u);
    CHECK(values[1].i == 12 && !nj_run_loop(vm, th, &frame, 31, &pc, 1024));
    method.code = mask;
    method.code_len = sizeof(mask);
    values[1].r = img;
    values[3].i = 2;
    nj_array_set_int(arr, 2, 0x12345678);
    width.flags |= NJ_ACC_SYNCHRONIZED;
    CHECK(!nj_run_loop(vm, th, &frame, 31, &pc, 1024));
    width.flags &= ~NJ_ACC_SYNCHRONIZED;
    site->ic_target = &height;
    CHECK(!nj_run_loop(vm, th, &frame, 31, &pc, 1024));
    site->ic_target = &width;
    th->nframes = NJ_MAX_FRAMES;
    CHECK(!nj_run_loop(vm, th, &frame, 31, &pc, 1024));
    th->nframes = 0;
    CHECK(nj_run_loop(vm, th, &frame, 31, &pc, 38) == 38);
    CHECK(!pc && values[3].i == 4 && vm->native_calls == calls + 28);
    CHECK(nj_array_get_int(arr, 2) == (0x12345678 & 0x87a354fe));
    method.code = local_fill;
    method.code_len = sizeof(local_fill);
    values[3].i = 2;
    CHECK(nj_run_loop(vm, th, &frame, 24, &pc, 14) == 14);
    CHECK(values[3].i == 3 && nj_array_get_int(arr, 2) == (nj_s4)0x87a354feu);
    /* A JIT can leave us at getWidth with a live index and receiver.
     * Mismatched operands, truncated branches and partial budgets fall back. */
    pc = 5;
    frame.stack[0].i = 2;
    frame.stack[1].r = img;
    CHECK(!nj_loop_image_invoke(vm, th, &frame, 2, &pc, 100));
    frame.stack[0].i = 3;
    frame.stack[1].r = self;
    CHECK(!nj_loop_image_invoke(vm, th, &frame, 2, &pc, 100));
    frame.stack[1].r = img;
    CHECK(!nj_loop_image_invoke(vm, th, &frame, 2, &pc, 13));
    CHECK(!nj_loop_image_invoke(vm, th, &frame, 0, &pc, 100));
    for (nj_u4 n = 0; n < sizeof(local_fill); ++n) {
        method.code_len = n;
        CHECK(!nj_loop_image_invoke(vm, th, &frame, 2, &pc, 100));
    }
    CHECK(pc == 5 && values[3].i == 3 && vm->native_calls == calls + 30);
    method.code_len = sizeof(local_fill);
    CHECK(nj_loop_image_invoke(vm, th, &frame, 2, &pc, 28) == 28 - 3);
    CHECK(!pc && values[3].i == 5 && vm->native_calls == calls + 34);
    method.code = fill;
    method.code_len = sizeof(fill);
    values[1].i = frame.stack[0].i = 7;
    CHECK(nj_loop_image_invoke(vm, th, &frame, 5, &pc, 32) == 32 - 4);
    CHECK(!pc && values[1].i == 9 && vm->native_calls == calls + 38);
    /* Keep the synthetic class and constant-pool entries alive until the
     * temporary VM has released every object and link. */
    free(th);
    nj_vm_destroy(vm);
}
#endif

int main(void)
{
#if NJ_ENABLE_HOT_FIELDS
    nj_port port = {0};
    nj_vm *vm;
    CHECK(nj_port_headless(&port) == NJ_OK);
    vm = nj_vm_create(&port, 2u * 1024u * 1024u);
    CHECK(vm);
    check_pixels(vm);
    nj_port_shutdown(&port);
#else
    (void)nj_run_loop;
#endif
    return 0;
}
