/* Exercise the private portable-dispatch leaf cache even in threaded builds.
 * Keep the library's public entry points and VM layout unchanged. */
#include "nj2me/nj_config.h"
#undef NJ_THREADED_DISPATCH
#undef NJ_ENABLE_SUPERINSTR
#define NJ_THREADED_DISPATCH 0
#define NJ_ENABLE_SUPERINSTR 0
#define nj_interp_run leaf_test_interp_run
#define nj_invoke_native leaf_test_invoke_native
#include "nj_interp.c"
#include "nj2me/nj_port_headless.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); \
} } while (0)

/* Rejection must leave the original call intact, including resolution. */
static void reject(nj_vm *vm, nj_method m, nj_value *args)
{
    interp_leaf plans[LEAF_COUNT] = {{0}};
    nj_value saved[3];
    nj_u8 hits = vm->cp_cache_hits;
    memcpy(saved, args, sizeof(saved));
    CHECK(!interp_leaf_run(vm, &m, args, plans));
    CHECK(!memcmp(saved, args, sizeof(saved)) && !vm->exception && vm->cp_cache_hits == hits);
}

static void guards(nj_vm *vm, nj_method m, nj_value *args, const char *wrong_desc)
{
    nj_method bad = m;
    bad.max_stack--; reject(vm, bad, args);
    bad = m; bad.max_locals--; reject(vm, bad, args);
    bad = m; bad.flags |= NJ_ACC_SYNCHRONIZED; reject(vm, bad, args);
    bad = m; bad.handler_count = 1; reject(vm, bad, args);
    bad = m; bad.desc = wrong_desc; reject(vm, bad, args); /* same slot count */
    m.owner->state = NJ_CLASS_LINKED; reject(vm, m, args);
    m.owner->state = NJ_CLASS_READY;
}

static void check_int_tests(nj_vm *vm)
{
    /* getfield #7 already consumed. Test -128, then reload the same field
     * and compare it against 7. Both taken and fall-through paths matter. */
    nj_u1 b[] = {0x10, 0x80, 0x9f, 0, 13,
                 0x2a, 0xb4, 0, 7, 0x10, 7, 0xa0, 0, 4, 3, 4};
    nj_u4 pc = 0;
    nj_u8 hits = vm->cp_cache_hits;
    CHECK(interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, -128) == 2 && pc == 15);
    CHECK(vm->cp_cache_hits == hits);
    pc = 0;
    CHECK(interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, 7) == 6 && pc == 14);
    CHECK(vm->cp_cache_hits == ++hits);
    pc = 0;
    CHECK(interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, 8) == 6 && pc == 15);
    CHECK(vm->cp_cache_hits == ++hits);
    pc = 0;
    CHECK(interp_int_tests(vm, b, sizeof(b), &pc, 6, 7, 7) == 2 && pc == 5);
    pc = 0;
    CHECK(interp_int_tests(vm, b, sizeof(b), &pc, 7, 8, 7) == 2 && pc == 5);
    pc = 0;
    CHECK(interp_int_tests(vm, b, 13, &pc, 7, 7, 7) == 2 && pc == 5);
    pc = 0;
    b[15] = 0xa7;
    CHECK(!interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, -128) && pc == 0);
    b[4] = 14;
    CHECK(!interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, -128) && pc == 0);
    b[3] = b[4] = 0xff;
    CHECK(!interp_int_tests(vm, b, sizeof(b), &pc, 7, 7, -128) && pc == 0);
    CHECK(vm->cp_cache_hits == hits);
}

static void check_gated_scale(nj_vm *vm)
{
    nj_u1 code[] = {
        0x1a,0xb2,0,1,0x68,0x07,0x7a,0x10,0xf7,0x60,0x3c,
        0xb2,0,2,0x9a,0,6,0x10,0xee,0x3c,0x1b,0xac
    };
    nj_class c = {.name="Scale", .state=NJ_CLASS_READY, .cp_count=3};
    nj_class cfg = {.name="Config", .state=NJ_CLASS_LINKED};
    nj_field fields[2] = {
        {.owner=&cfg, .flags=NJ_ACC_STATIC, .ptype=NJ_PT_INT, .desc="I", .offset=0},
        {.owner=&cfg, .flags=NJ_ACC_STATIC, .ptype=NJ_PT_BOOLEAN, .desc="Z", .offset=1}
    };
    nj_method m = {.owner=&c, .desc="(I)I", .code=code, .code_len=sizeof(code),
                   .flags=NJ_ACC_STATIC, .max_stack=2, .max_locals=2, .arg_slots=1};
    nj_value args[3] = {{0}}, slots[2] = {{0}}, moved[2] = {{0}};
    nj_value *saved = vm->statics;
    nj_u4 count = vm->nstatics;
    nj_cpentry *e[2];
    interp_leaf plans[LEAF_COUNT] = {{0}};
    vm->statics = slots;
    vm->nstatics = 2;
    reject(vm, m, args); /* unresolved */
    for (unsigned j = 0; j < 2; ++j) {
        unsigned i = nj_cp_key_hash(&c, j+1) & (vm->cp_cache_size - 1u);
        while (vm->cp_cache[i].used) i = (i+1u) & (vm->cp_cache_size - 1u);
        e[j] = &vm->cp_cache[i];
        *e[j] = (nj_cpentry){.used=1, .cls=&c, .cp_index=j+1,
                             .kind=NJ_LINK_FIELD_STATIC, .target=&fields[j]};
    }
    reject(vm, m, args); /* class initialization still required */
    cfg.state = NJ_CLASS_READY;
    guards(vm, m, args, "(F)I");
    code[16] = 5; reject(vm, m, args); code[16] = 6;
    fields[1].ptype = NJ_PT_BYTE; reject(vm, m, args);
    fields[1].ptype = NJ_PT_BOOLEAN;
    vm->nstatics = 1; reject(vm, m, args); vm->nstatics = 2;
    slots[0].i = 3;
    args[0].i = 128;
    CHECK(interp_leaf_run(vm, &m, args, plans) == 14 && args[0].i == -18);
    *(nj_u1 *)&slots[1] = 1;
    args[0].i = -17;
    CHECK(interp_leaf_run(vm, &m, args, plans) == 12 && args[0].i == -13);
    /* Growing the static table must not leave a cached address behind. */
    vm->statics = moved;
    moved[0].i = 2;
    *(nj_u1 *)&moved[1] = 1;
    args[0].i = 0x7fffffff;
    CHECK(interp_leaf_run(vm, &m, args, plans) == 12 && args[0].i == -10);
    memset(plans, 0, sizeof(plans));
    code[14] = 0x99;
    code[5] = 3; /* shift zero */
    args[0].i = 2;
    CHECK(interp_leaf_run(vm, &m, args, plans) == 14 && args[0].i == -18);
    *(nj_u1 *)&moved[1] = 0;
    moved[0].i = 0x40000000;
    args[0].i = 2;
    CHECK(interp_leaf_run(vm, &m, args, plans) == 12 && args[0].i == 0x7ffffff7);
    vm->statics = saved;
    vm->nstatics = count;
    *e[1] = (nj_cpentry){0};
    *e[0] = (nj_cpentry){0};
}

static void check_type_site(nj_vm *vm)
{
    static const nj_u1 bytes[] = {0, 0, 2, 0, 4};
    nj_u4 cp[] = {0, (1u << 4) | NJ_CP_CLASS, 0, (3u << 4) | NJ_CP_CLASS, 0};
    const char *names[] = {NULL, NULL, "[I", NULL, "java/lang/Object"};
    const char *others[] = {NULL, NULL, "[B", NULL, "[I"};
    nj_class owner = {.cp_info=cp, .cp_count=5, .cp_utf8=names,
                      .data=bytes, .data_len=sizeof(bytes)};
    nj_class other = owner;
    nj_method m = {.owner=&owner};
    nj_ref ints = nj_int_array_new(vm, 2), buf = nj_byte_array_new(vm, 2);
    interp_type_site site = {0};
    nj_s4 result = -1;
    CHECK(ints && buf);
    other.cp_utf8 = others;
    CHECK(interp_op_typecheck(vm, &m, 1, ints, 1, NULL, &site) == NJ_OK);
    CHECK(site.exact == ints->cls && site.owner == &owner);
    CHECK(interp_op_typecheck(vm, &m, 1, ints, 0, &result, &site) == NJ_OK && result == 1);
    CHECK(interp_op_typecheck(vm, &m, 1, buf, 0, &result, &site) == NJ_OK && !result);
    CHECK(interp_op_typecheck(vm, &m, 1, buf, 1, NULL, &site) == NJ_ERR);
    nj_clear_exception(vm);
    m.owner = &other;
    CHECK(interp_op_typecheck(vm, &m, 1, ints, 0, &result, &site) == NJ_OK && !result);
    CHECK(interp_op_typecheck(vm, &m, 1, buf, 0, &result, &site) == NJ_OK && result == 1);
    CHECK(interp_op_typecheck(vm, &m, 3, buf, 0, &result, &site) == NJ_OK && !result);
    m.owner = &owner;
    CHECK(interp_op_typecheck(vm, &m, 3, ints, 0, &result, &site) == NJ_OK && result == 1);
}

int main(void)
{
    static const nj_u1 fixed[] = {0x1a,0x85,0x1b,0x85,0x69,0x10,16,0x7b,0x88,0xac};
    static const nj_u1 scale[] = {0x1a,0x86,0x12,1,0x6a,0xae};
    static const nj_u1 convert[] = {0x22,0x12,1,0x6a,0x8b,0xac};
    static const nj_u1 bits[] = {0x2a,0xb4,0,2,0x1f,0x7f,9,0x94,0x99,0,5,4,0xac,3,0xac};
    static const nj_u1 value[] = {0x2a,0xb4,0,2,2,0xa0,0,5,4,0xac,3,0xac};
    static const nj_u1 data[] = {0,0x40,0,0,0}; /* 2.0f */
    nj_u4 info[] = {0,16 | NJ_CP_FLOAT,0};
    nj_class c = {.name="Leaf", .state=NJ_CLASS_READY, .instance_size=sizeof(nj_object)+8,
                  .data=data, .data_len=sizeof(data), .cp_info=info, .cp_count=3};
    nj_method mul = {.owner=&c, .desc="(II)I", .code=fixed, .code_len=sizeof(fixed),
                     .flags=NJ_ACC_STATIC, .max_stack=4, .max_locals=2, .arg_slots=2};
    nj_method from = {.owner=&c, .desc="(I)F", .code=scale, .code_len=sizeof(scale),
                      .flags=NJ_ACC_STATIC, .max_stack=2, .max_locals=1, .arg_slots=1};
    nj_method to = {.owner=&c, .desc="(F)I", .code=convert, .code_len=sizeof(convert),
                    .flags=NJ_ACC_STATIC, .max_stack=2, .max_locals=1, .arg_slots=1};
    nj_method mask = {.owner=&c, .desc="(J)Z", .code=bits, .code_len=sizeof(bits),
                      .max_stack=4, .max_locals=3, .arg_slots=2};
    nj_method cmp = {.owner=&c, .desc="()Z", .code=value, .code_len=sizeof(value),
                     .max_stack=2, .max_locals=1};
    nj_field field = {.owner=&c, .desc="J", .ptype=NJ_PT_LONG, .offset=sizeof(nj_object)};
    interp_leaf plans[LEAF_COUNT] = {{0}};
    nj_value a[3] = {{0}};
    nj_port port;
    nj_vm *vm;
    nj_ref obj;
    nj_cpentry *e;
    CHECK(nj_port_headless(&port) == NJ_OK);
    vm = nj_vm_create(&port, 1024u * 1024u);
    CHECK(vm && vm->cp_cache_size);
    check_type_site(vm);
    check_int_tests(vm);
    check_gated_scale(vm);
    guards(vm, mul, a, "(J)I");
    guards(vm, from, a, "(F)F");
    guards(vm, to, a, "(I)I");
    a[0].i = -1234567; a[1].i = 65537;
    CHECK(interp_leaf_run(vm, &mul, a, plans) == 9 && a[0].i == -1234586);
#if NJ_ENABLE_ENGINE
    {
        struct nj_engine *old = nj_engine_current(vm);
        CHECK(nj_engine_install(vm, nj_engine_null()) == NJ_OK);
        reject(vm, mul, a);
        CHECK(!interp_leaf_run(vm, &mul, a, plans) && a[0].i == -1234586);
        CHECK(nj_engine_install(vm, old) == NJ_OK);
    }
#endif
    info[1] = 16 | NJ_CP_STRING; reject(vm, from, a);
    info[1] = 16 | NJ_CP_FLOAT;
    a[0].i = -7;
    CHECK(interp_leaf_run(vm, &from, a, plans) == 5 && a[0].f == -14.0f);
    a[0].bits = 0x7fc00000u;
    CHECK(interp_leaf_run(vm, &to, a, plans) == 5 && a[0].i == 0);
    a[0].bits = 0x7f800000u;
    CHECK(interp_leaf_run(vm, &to, a, plans) == 5 && a[0].i == INT32_MAX);

    obj = nj_new_instance(vm, &c);
    CHECK(obj);
    a[0].r = obj;
    reject(vm, mask, a); /* unresolved */
    e = &vm->cp_cache[nj_cp_key_hash(&c, 2) & (vm->cp_cache_size - 1u)];
    nj_cpentry saved = *e;
    *e = (nj_cpentry){.used=1, .cls=&c, .cp_index=2, .target=&field, .kind=NJ_LINK_FIELD_STATIC};
    reject(vm, mask, a);
    e->kind = NJ_LINK_FIELD_INST;
    guards(vm, mask, a, "(II)Z");
    field.desc = "I"; reject(vm, mask, a);
    field.desc = "J";
    a[0].r = NULL; reject(vm, mask, a);
    nj_field_write_long_fast(vm, obj, &field, (nj_s8)1 << 40);
    a[0].r = obj; a[1].j = 1;
    CHECK(interp_leaf_run(vm, &mask, a, plans) == 9 && a[0].i == 0);
    a[0].r = obj; a[1].j = (nj_s8)1 << 40;
    CHECK(interp_leaf_run(vm, &mask, a, plans) == 9 && a[0].i == 1);
    field.desc = "I"; field.ptype = NJ_PT_INT;
    nj_field_write_int_fast(vm, obj, &field, -1);
    a[0].r = obj;
    guards(vm, cmp, a, "()I");
    CHECK(interp_leaf_run(vm, &cmp, a, plans) == 6 && a[0].i == 1);
    {
        static const nj_u1 zero[] = {0x2a,0xb4,0,2,0x9a,0,5,4,0xac,3,0xac};
        static const nj_u1 nonzero[] = {0x2a,0xb4,0,2,0x99,0,5,4,0xac,3,0xac};
        nj_method eq = {.owner=&c, .desc="()Z", .code=zero, .code_len=sizeof(zero),
                        .max_stack=1, .max_locals=1};
        nj_method ne = eq;
        ne.code = nonzero;
        a[0].r = obj;
        guards(vm, eq, a, "()I");
        CHECK(interp_leaf_run(vm, &eq, a, plans) == 5 && !a[0].i);
        a[0].r = obj;
        CHECK(interp_leaf_run(vm, &ne, a, plans) == 5 && a[0].i);
        nj_field_write_int_fast(vm, obj, &field, 0);
        a[0].r = obj;
        CHECK(interp_leaf_run(vm, &ne, a, plans) == 5 && !a[0].i);
        a[0].r = obj;
        CHECK(interp_leaf_run(vm, &eq, a, plans) == 5 && a[0].i);
    }
    {
        static const nj_u1 read[] = {0x2a,0xb4,0,2,0x1b,0x2e,0xac};
        nj_method at = {.owner=&c, .desc="(I)I", .code=read, .code_len=sizeof(read),
                        .max_stack=2, .max_locals=2, .arg_slots=1};
        nj_ref arr = nj_new_array(vm, NULL, 2, NJ_ARRAY_T_INT);
        nj_ref other = nj_new_array(vm, NULL, 1, NJ_ARRAY_T_BYTE);
        CHECK(arr && other);
        a[0].r = obj; a[1].i = 1;
        reject(vm, at, a);
        field.desc = "[I"; field.ptype = NJ_PT_OBJECT;
        guards(vm, at, a, "(I)F");
        nj_field_write_ref_fast(vm, obj, &field, NULL);
        reject(vm, at, a);
        nj_field_write_ref_fast(vm, obj, &field, arr);
        nj_array_set_int(arr, 1, INT32_MIN);
        CHECK(interp_leaf_run(vm, &at, a, plans) == 5 && a[0].i == INT32_MIN);
        a[0].r = obj; a[1].i = -1;
        reject(vm, at, a);
        a[1].i = 2; reject(vm, at, a);
        a[1].i = 0;
        nj_field_write_ref_fast(vm, obj, &field, other);
        CHECK(!interp_leaf_run(vm, &at, a, plans) && a[0].r == obj && !a[1].i);
        nj_field_write_ref_fast(vm, obj, &field, arr);
        nj_array_set_int(arr, 0, 123);
        CHECK(interp_leaf_run(vm, &at, a, plans) == 5 && a[0].i == 123);
        {
            /* The same virtual link first hits twice, then sees an override
             * whose receiver must not be read using the old field layout. */
            static const nj_u1 calls[] = {
                0x2a,3,0xb6,0,1,0x57, 0x2a,3,0xb6,0,1,0x57,
                0x2b,3,0xb6,0,1,0xac
            };
            static const nj_u1 ret[] = {0x10,9,0xac};
            nj_class sub = {.name="Child", .state=NJ_CLASS_READY, .super=&c,
                            .instance_size=sizeof(nj_object)+8};
            nj_method override = {.owner=&sub, .desc="(I)I", .code=ret, .code_len=sizeof(ret),
                                  .max_stack=1, .max_locals=2, .arg_slots=1};
            nj_method caller = {.owner=&c, .desc="(LLeaf;LLeaf;)I", .code=calls,
                                .code_len=sizeof(calls), .max_stack=2, .max_locals=2,
                                .arg_slots=2, .flags=NJ_ACC_STATIC};
            nj_thread *th = nj_thread_create(vm, NULL, 0);
            nj_thread *old = vm->cur;
            unsigned i = nj_cp_key_hash(&c, 1) & (vm->cp_cache_size - 1u);
            nj_cpentry *site;
            nj_status st;
            nj_u8 before = vm->insns;
            while (vm->cp_cache[i].used) i = (i + 1u) & (vm->cp_cache_size - 1u);
            site = &vm->cp_cache[i];
            *site = (nj_cpentry){.used=1, .cls=&c, .cp_index=1, .kind=NJ_LINK_METHOD_INST,
                                 .target=&at, .recv_cls=&c, .ic_target=&at,
                                 .recv_cls2=&sub, .ic_target2=&override};
            CHECK(th);
            vm->cur = th;
            th->top[0].r = obj;
            th->top[1].r = nj_new_instance(vm, &sub);
            CHECK(th->top[1].r && nj_frame_push(vm, th, &caller, th->top, 2) == NJ_OK);
            do { st = leaf_test_interp_run(vm, th, 0); } while (st == NJ_ERR_YIELD);
            CHECK(st == NJ_OK && !vm->exception && th->ret_value.i == 9);
            CHECK(vm->insns - before == 24);
            nj_thread_destroy(vm, th);
            vm->cur = old;
            *site = (nj_cpentry){0};
        }
    }
    *e = saved;
    nj_vm_destroy(vm);
    nj_port_shutdown(&port);
    return 0;
}
