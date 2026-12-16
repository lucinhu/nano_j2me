/*
 * Bounded MIPS32 (MIPS-I / XCPU little-endian) baseline blocks with guard
 * faults, forward branches and bounded loops.
 *
 * A generated block has the ABI
 *     nj_u4 block(nj_value *incoming_sp, nj_value *locals, nj_u4 budget)
 * using O32 conventions:
 *   $a0 ($4) = incoming_sp (untouched base pointer)
 *   $a1 ($5) = locals      (untouched base pointer)
 *   $a2 ($6) = budget      (adjusted by -window_insns before loop entry)
 *   $v1 ($3) = completed-bytecode counter
 *   $v0 ($2) = return value
 * plus caller-saved temporaries $t0..$t6 ($8..$14). It never touches $sp,
 * $ra, callee-saved $s0..$s7, the interpreter stack, or any Java frame.
 *
 * Every branch/jump emits an explicit delay-slot nop, and loads track a
 * 1-cycle load-delay hazard register so MIPS-I cores (no load interlocks)
 * never observe stale loaded values.
 */
#include "nj_jit_internal.h"

#if NJ_ENABLE_JIT

enum {
    M_ZERO = 0,
    M_V0 = 2,
    M_V1 = 3,
    M_SP_ARG = 4,     /* $a0 */
    M_LOCALS_ARG = 5, /* $a1 */
    M_A2 = 6,         /* $a2 */
    M_T0 = 8,
    M_T1 = 9,
    M_T2 = 10,
    M_T3 = 11,
    M_T4 = 12,
    M_T5 = 13,
    M_T6 = 14,
    M_RA = 31,

    M_SLOT_BYTES = (int)sizeof(nj_value),
    M_OBJ_DATA   = (int)offsetof(nj_object, u),
    M_OBJ_LENGTH = (int)offsetof(nj_object, length),
    M_OBJ_KIND   = (int)offsetof(nj_object, kind),
    M_OBJ_AFLAGS = (int)offsetof(nj_object, aflags)
};

#ifndef NJ_JIT_MIPS32_REG_CACHE
#  define NJ_JIT_MIPS32_REG_CACHE 1
#endif

#if NJ_JIT_MIPS32_REG_CACHE
typedef struct mips_cached {
    unsigned base;
    int offset;
    int memory;
    int known;
    nj_u4 value;
} mips_cached;
#endif

enum {
    M_FIX_FAULT = 0u,
    M_FIX_EXIT  = 1u,
    M_FIX_LABEL = 2u,
    M_FIX_SKIP  = 3u
};

#define M_MAX_FIXUPS 256u
#define M_NO_LABEL ((nj_size)(-1))

#if defined(__GNUC__)
#  define M_NOINLINE __attribute__((noinline))
#else
#  define M_NOINLINE
#endif

typedef struct mips_fixup {
    nj_size at;       /* byte offset of the branch word */
    nj_u4 word;       /* branch word with zero displacement */
    nj_u1 kind;       /* M_FIX_* */
    nj_u2 target;
} mips_fixup;

typedef struct mips_writer {
    nj_u1 *buf;
    nj_size used;
    nj_size capacity;
    int failed;
    unsigned nfixups;
    mips_fixup fixups[M_MAX_FIXUPS];
    int counter;
    unsigned pending;
    int loop;
    int load_reg;       /* >= 0 when immediately preceding insn was a load into rt */
    int hilo_cooldown;  /* cycles remaining before next mult/div */
#if NJ_JIT_MIPS32_REG_CACHE
    mips_cached regs[2];
#endif
} mips_writer;

typedef struct mips_bytecode {
    unsigned op;
    unsigned local;
    int immediate;
    int need;
    int change;
    nj_u4 length;
    const nj_field *field;
    int guarding;
    int static_guard;
    int branch;       /* 0 none, 1 conditional, 2 unconditional */
    nj_u4 target;
} mips_bytecode;

/* ---- register cache -------------------------------------------------- */

#if NJ_JIT_MIPS32_REG_CACHE
static mips_cached *mips_reg(mips_writer *w, unsigned reg)
{
    return reg == M_T0 ? &w->regs[0] :
           (reg == M_T1 ? &w->regs[1] : NULL);
}

static int mips_constant(mips_writer *w, unsigned reg, nj_u4 *value)
{
    mips_cached *c = mips_reg(w, reg);
    if (reg == M_ZERO) {
        *value = 0u;
        return 1;
    }
    if (!c || !c->known) return 0;
    *value = c->value;
    return 1;
}

static void mips_result(mips_writer *w, unsigned reg, int known, nj_u4 value)
{
    mips_cached *c = mips_reg(w, reg);
    if (!c) return;
    c->memory = 0;
    c->known = known;
    c->value = value;
}

static int mips_at(mips_writer *w, unsigned reg, unsigned base, int offset)
{
    mips_cached *c = mips_reg(w, reg);
    return c && c->memory && c->base == base && c->offset == offset;
}

static void mips_forget_memory(mips_writer *w)
{
    w->regs[0].memory = 0;
    w->regs[1].memory = 0;
}

static void mips_record_store(mips_writer *w, unsigned rs, unsigned base,
                              int offset, int width)
{
    unsigned i;
    for (i = 0u; i < 2u; ++i) {
        mips_cached *c = &w->regs[i];
        if (c->memory && (c->base != base ||
            (c->offset < offset + width && offset < c->offset + 4))) {
            c->memory = 0;
        }
    }
    if (width == 4) {
        mips_cached *c = mips_reg(w, rs);
        if (c) {
            c->base = base;
            c->offset = offset;
            c->memory = 1;
        }
    }
}

static nj_u4 mips_sar(nj_u4 value, unsigned shift)
{
    shift &= 31u;
    if (shift == 0u) return value;
    return (value >> shift) |
           ((value & 0x80000000u) ? (0xffffffffu << (32u - shift)) : 0u);
}
#else
static void mips_forget_memory(mips_writer *w) { (void)w; }
static void mips_result(mips_writer *w, unsigned reg, int known, nj_u4 value)
{
    (void)w; (void)reg; (void)known; (void)value;
}
#endif

static void mips_forget_values(mips_writer *w)
{
    mips_forget_memory(w);
#if NJ_JIT_MIPS32_REG_CACHE
    w->regs[0].known = 0;
    w->regs[1].known = 0;
#endif
}

/* ---- low-level MIPS-I little-endian emission ------------------------- */

static int mips_imm16(int value)
{
    return value >= -32768 && value <= 32767;
}

static void mips_raw_u32(mips_writer *w, nj_u4 word)
{
    if (w->failed) return;
    if (w->used > w->capacity || w->capacity - w->used < 4u) {
        w->failed = 1;
        return;
    }
    w->buf[w->used++] = (nj_u1)word;
    w->buf[w->used++] = (nj_u1)(word >> 8);
    w->buf[w->used++] = (nj_u1)(word >> 16);
    w->buf[w->used++] = (nj_u1)(word >> 24);
}

static void mips_emit_nop(mips_writer *w)
{
    mips_raw_u32(w, 0x00000000u);
    w->load_reg = -1;
    if (w->hilo_cooldown > 0) w->hilo_cooldown--;
}

static void mips_flush_load(mips_writer *w)
{
    if (w->load_reg >= 0) {
        mips_emit_nop(w);
    }
}

static void mips_prepare_issue(mips_writer *w, int r1, int r2, int is_hilo_start)
{
    if (w->load_reg > 0 && (r1 == w->load_reg || r2 == w->load_reg)) {
        mips_emit_nop(w);
    }
    if (is_hilo_start) {
        while (w->hilo_cooldown > 0) {
            mips_emit_nop(w);
        }
    }
}

static void mips_u32_insn(mips_writer *w, nj_u4 word, int r1, int r2,
                          int next_load, int is_hilo_start, int next_hilo_cool)
{
    mips_prepare_issue(w, r1, r2, is_hilo_start);
    mips_raw_u32(w, word);
    w->load_reg = next_load;
    if (next_hilo_cool > 0) {
        w->hilo_cooldown = next_hilo_cool;
    } else if (w->hilo_cooldown > 0) {
        w->hilo_cooldown--;
    }
}

static void mips_li(mips_writer *w, unsigned rd, nj_s4 value);

static void mips_r(mips_writer *w, unsigned rs, unsigned rt, unsigned rd,
                   unsigned sa, unsigned funct)
{
    nj_u4 word = ((nj_u4)(rs & 31u) << 21) | ((nj_u4)(rt & 31u) << 16) |
                 ((nj_u4)(rd & 31u) << 11) | ((nj_u4)(sa & 31u) << 6) |
                 (nj_u4)(funct & 63u);
    int r1 = (rs != M_ZERO) ? (int)rs : -1;
    int r2 = (rt != M_ZERO) ? (int)rt : -1;
    int hilo_start = (funct == 0x18u || funct == 0x1au); /* mult / div */
    int hilo_cool = (funct == 0x10u || funct == 0x12u) ? 2 : 0; /* mfhi / mflo */
    mips_u32_insn(w, word, r1, r2, -1, hilo_start, hilo_cool);
}

static void mips_i(mips_writer *w, unsigned op, unsigned rs, unsigned rt,
                   int imm16, int rt_is_src, int next_load)
{
    nj_u4 word;
    int r1 = (rs != M_ZERO) ? (int)rs : -1;
    int r2 = (rt_is_src && rt != M_ZERO) ? (int)rt : -1;
    word = ((nj_u4)(op & 63u) << 26) | ((nj_u4)(rs & 31u) << 21) |
           ((nj_u4)(rt & 31u) << 16) | ((nj_u4)imm16 & 0xffffu);
    mips_u32_insn(w, word, r1, r2, next_load, 0, 0);
}

static void mips_addu(mips_writer *w, unsigned rd, unsigned rs, unsigned rt)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 a, b, val;
    if (mips_constant(w, rs, &a) && mips_constant(w, rt, &b)) {
        val = a + b;
        mips_li(w, rd, (nj_s4)val);
        return;
    }
#endif
    mips_r(w, rs, rt, rd, 0u, 0x21u);
    mips_result(w, rd, 0, 0u);
}

static void mips_subu(mips_writer *w, unsigned rd, unsigned rs, unsigned rt)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 a, b, val;
    if (mips_constant(w, rs, &a) && mips_constant(w, rt, &b)) {
        val = a - b;
        mips_li(w, rd, (nj_s4)val);
        return;
    }
#endif
    mips_r(w, rs, rt, rd, 0u, 0x23u);
    mips_result(w, rd, 0, 0u);
}

static void mips_addiu(mips_writer *w, unsigned rt, unsigned rs, int imm16)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 a = 0u;
    int known = mips_constant(w, rs, &a);
    nj_u4 val = a + (nj_u4)(nj_s4)imm16;
    if (rs != M_ZERO && imm16 == 0 && rt == rs) {
        return;
    }
#endif
    if (!mips_imm16(imm16)) {
        w->failed = 1;
        return;
    }
    mips_i(w, 0x09u, rs, rt, imm16, 0, -1);
#if NJ_JIT_MIPS32_REG_CACHE
    mips_result(w, rt, known, val);
#endif
}

static void mips_ori(mips_writer *w, unsigned rt, unsigned rs, unsigned imm16)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 a = 0u;
    int known = mips_constant(w, rs, &a);
    nj_u4 val = a | (imm16 & 0xffffu);
#endif
    mips_i(w, 0x0du, rs, rt, (int)(imm16 & 0xffffu), 0, -1);
#if NJ_JIT_MIPS32_REG_CACHE
    mips_result(w, rt, known, val);
#endif
}

static void mips_lui(mips_writer *w, unsigned rt, unsigned imm16)
{
    mips_i(w, 0x0fu, 0u, rt, (int)(imm16 & 0xffffu), 0, -1);
    mips_result(w, rt, 1, (nj_u4)(imm16 & 0xffffu) << 16);
}

static void mips_li(mips_writer *w, unsigned rd, nj_s4 value)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 previous;
    if (mips_constant(w, rd, &previous) && previous == (nj_u4)value) return;
#endif
    if (mips_imm16(value)) {
        mips_addiu(w, rd, M_ZERO, value);
        return;
    }
    if ((nj_u4)value <= 0xffffu) {
        mips_ori(w, rd, M_ZERO, (unsigned)value);
        return;
    }
    {
        unsigned hi = ((nj_u4)value >> 16) & 0xffffu;
        unsigned lo = (nj_u4)value & 0xffffu;
        mips_lui(w, rd, hi);
        if (lo != 0u) {
            mips_ori(w, rd, rd, lo);
        }
    }
}

/* Fixed-size (lui + ori) constant for epilogue stubs so the space budgeted
 * for every stub is exactly the space it consumes. */
static void mips_li_wide(mips_writer *w, unsigned rd, nj_u4 value)
{
    mips_lui(w, rd, (value >> 16) & 0xffffu);
    mips_ori(w, rd, rd, value & 0xffffu);
}

static void mips_flush_count(mips_writer *w)
{
    if (w->counter && w->pending != 0u) {
        mips_addiu(w, M_V1, M_V1, (int)w->pending);
        w->pending = 0u;
    }
}

static void mips_load(mips_writer *w, unsigned rt, unsigned base, int offset)
{
#if NJ_JIT_MIPS32_REG_CACHE
    unsigned other = (rt == M_T0) ? M_T1 : M_T0;
    mips_cached *c;
    if (mips_at(w, rt, base, offset)) return;
    if (mips_at(w, other, base, offset)) {
        mips_r(w, other, M_ZERO, rt, 0u, 0x21u); /* addu rt, other, zero */
        c = mips_reg(w, rt);
        if (c) {
            *c = *mips_reg(w, other);
        }
        return;
    }
#endif
    if (!mips_imm16(offset)) {
        w->failed = 1;
        return;
    }
    mips_i(w, 0x23u, base, rt, offset, 0, (int)rt); /* lw */
#if NJ_JIT_MIPS32_REG_CACHE
    c = mips_reg(w, rt);
    if (c) {
        c->base = base;
        c->offset = offset;
        c->memory = 1;
        c->known = 0;
    }
#endif
}

static void mips_store_w(mips_writer *w, unsigned rs, unsigned base, int offset)
{
    if (!mips_imm16(offset)) {
        w->failed = 1;
        return;
    }
    mips_i(w, 0x2bu, base, rs, offset, 1, -1); /* sw */
#if NJ_JIT_MIPS32_REG_CACHE
    if (base == M_SP_ARG || base == M_LOCALS_ARG) {
        mips_record_store(w, rs, base, offset, 4);
    } else {
        mips_forget_memory(w);
    }
#endif
}

static void mips_load_mem(mips_writer *w, unsigned op, unsigned rt,
                          unsigned base, int offset)
{
    if (!mips_imm16(offset)) {
        w->failed = 1;
        return;
    }
    mips_i(w, op, base, rt, offset, 0, (int)rt);
    mips_result(w, rt, 0, 0u);
    mips_forget_memory(w);
}

static void mips_store_mem(mips_writer *w, unsigned op, unsigned rs,
                           unsigned base, int offset)
{
    if (!mips_imm16(offset)) {
        w->failed = 1;
        return;
    }
    mips_i(w, op, base, rs, offset, 1, -1);
    mips_forget_memory(w);
}

static void mips_copy_slot(mips_writer *w, unsigned dst, int dst_offset,
                           unsigned src, int src_offset)
{
    mips_load(w, M_T0, src, src_offset);
    mips_load(w, M_T1, src, src_offset + 4);
    mips_store_w(w, M_T0, dst, dst_offset);
    mips_store_w(w, M_T1, dst, dst_offset + 4);
}

/* ---- branches, delay slots, and fixups ------------------------------- */

static void mips_branch_raw(mips_writer *w, unsigned opcode, unsigned rs,
                            unsigned rt, unsigned kind, unsigned target)
{
    nj_u4 word = ((nj_u4)(opcode & 63u) << 26) |
                 ((nj_u4)(rs & 31u) << 21) | ((nj_u4)(rt & 31u) << 16);
    int r1 = (rs != M_ZERO) ? (int)rs : -1;
    int r2 = ((opcode == 0x04u || opcode == 0x05u) && rt != M_ZERO) ? (int)rt : -1;
    mips_prepare_issue(w, r1, r2, 0);
    if (w->failed) return;
    if (w->nfixups >= M_MAX_FIXUPS) {
        w->failed = 1;
        return;
    }
    if (w->used > w->capacity || w->capacity - w->used < 8u) {
        w->failed = 1;
        return;
    }
    w->fixups[w->nfixups].at = w->used;
    w->fixups[w->nfixups].word = word;
    w->fixups[w->nfixups].kind = (nj_u1)kind;
    w->fixups[w->nfixups].target = (nj_u2)target;
    w->nfixups++;
    mips_raw_u32(w, word);
    w->load_reg = -1;
    if (w->hilo_cooldown > 0) w->hilo_cooldown--;
    mips_emit_nop(w); /* branch delay slot */
}

static void mips_guard_zero(mips_writer *w, unsigned rs, unsigned fault)
{
    mips_branch_raw(w, 0x04u, rs, M_ZERO, M_FIX_FAULT, fault); /* beq rs, zero */
}

static void mips_guard_nonzero(mips_writer *w, unsigned rs, unsigned fault)
{
    mips_branch_raw(w, 0x05u, rs, M_ZERO, M_FIX_FAULT, fault); /* bne rs, zero */
}

static void mips_guard_geu(mips_writer *w, unsigned rs1, unsigned rs2,
                           unsigned kind, unsigned target)
{
    /* fault/exit if rs1 >=u rs2 (i.e., sltu t6, rs1, rs2 == 0) */
    mips_r(w, rs1, rs2, M_T6, 0u, 0x2bu); /* sltu */
    mips_branch_raw(w, 0x04u, M_T6, M_ZERO, kind, target); /* beq t6, zero */
}

static void mips_guard_ltu(mips_writer *w, unsigned rs1, unsigned rs2,
                           unsigned kind, unsigned target)
{
    /* fault/exit if rs1 <u rs2 */
    mips_r(w, rs1, rs2, M_T6, 0u, 0x2bu); /* sltu */
    mips_branch_raw(w, 0x05u, M_T6, M_ZERO, kind, target); /* bne t6, zero */
}

static void mips_ret(mips_writer *w)
{
    mips_r(w, M_RA, 0u, 0u, 0u, 0x08u); /* jr $ra */
    mips_emit_nop(w);
}

static void mips_patch_branch(nj_u1 *buf, const mips_fixup *f, nj_size target,
                              int *failed)
{
    nj_s4 diff = (nj_s4)target - ((nj_s4)f->at + 4);
    nj_s4 disp = diff >> 2;
    nj_u4 word;
    if ((diff & 3) != 0 || !mips_imm16(disp)) {
        *failed = 1;
        return;
    }
    word = (f->word & 0xffff0000u) | ((nj_u4)disp & 0xffffu);
    buf[f->at] = (nj_u1)word;
    buf[f->at + 1u] = (nj_u1)(word >> 8);
    buf[f->at + 2u] = (nj_u1)(word >> 16);
    buf[f->at + 3u] = (nj_u1)(word >> 24);
}

static unsigned mips_emit_skip_nonzero(mips_writer *w, unsigned rs)
{
    unsigned idx = w->nfixups;
    mips_branch_raw(w, 0x05u, rs, M_ZERO, M_FIX_SKIP, 0u);
    return idx;
}

static nj_u4 mips_fault_word(unsigned index, nj_u4 completed)
{
    return NJ_JIT_FAULT_BIT |
           ((nj_u4)(index & NJ_JIT_FAULT_INDEX_MASK) <<
            NJ_JIT_FAULT_INDEX_SHIFT) |
           (completed & NJ_JIT_FAULT_COMPLETED_MASK);
}

/* ---- decoding -------------------------------------------------------- */

static int mips_s8(unsigned value)
{
    return value < 128u ? (int)value : (int)value - 256;
}

static int mips_s16(unsigned value)
{
    return value < 32768u ? (int)value : (int)value - 65536;
}

static const nj_field *mips_field_operand(nj_vm *vm, const nj_method *m,
                                          nj_u4 index)
{
    const nj_field *f;
    nj_u4 last;
    if (!vm) return NULL;
    f = nj_jit_instance_field(vm, m->owner, index);
    if (!f) return NULL;
    if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) last = 1u;
    else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) last = 2u;
    else last = (nj_u4)(f->width == 2u ? 8u : 4u);
    if ((nj_u4)f->offset + last > 32767u) return NULL;
    return f;
}

static int mips_static_operand(nj_vm *vm, const nj_method *m, nj_u4 index,
                               mips_bytecode *b)
{
    const nj_field *f = nj_jit_static_field(vm, m->owner, index);
    if (!f) return 0;
    b->field = f;
    b->static_guard = f->owner && f->owner->state != NJ_CLASS_READY;
    return 1;
}

static int mips_decode(nj_vm *vm, const nj_method *m, nj_u4 pc, mips_bytecode *b)
{
    const nj_u1 *code = m->code + pc;
    nj_u4 left = m->code_len - pc;
    unsigned op = code[0];
    int wide = 0;
    int slots;
    b->local = 0u;
    b->immediate = 0;
    b->need = 0;
    b->change = 0;
    b->length = 1u;
    b->field = NULL;
    b->guarding = 0;
    b->static_guard = 0;
    b->branch = 0;
    b->target = pc;

    if (op == 0xc4u) {
        if (left < 4u) return 0;
        op = code[1];
        if (!((op >= 0x15u && op <= 0x19u) ||
              (op >= 0x36u && op <= 0x3au) || op == 0x84u)) return 0;
        wide = 1;
        b->local = ((unsigned)code[2] << 8) | code[3];
        b->length = 4u;
    } else if ((op >= 0x15u && op <= 0x19u) ||
               (op >= 0x36u && op <= 0x3au) || op == 0x84u) {
        if (left < 2u) return 0;
        b->local = code[1];
        b->length = 2u;
    } else if (op >= 0x1au && op <= 0x2du) {
        b->local = (op - 0x1au) % 4u;
        op = 0x15u + (op - 0x1au) / 4u;
    } else if (op >= 0x3bu && op <= 0x4eu) {
        b->local = (op - 0x3bu) % 4u;
        op = 0x36u + (op - 0x3bu) / 4u;
    }
    b->op = op;

    if ((op >= 0x15u && op <= 0x19u) ||
        (op >= 0x36u && op <= 0x3au)) {
        unsigned type = op >= 0x36u ? op - 0x36u : op - 0x15u;
        slots = (type == 1u || type == 3u) ? 2 : 1;
        if (slots == 2 && !NJ_ENABLE_LONG) return 0;
        if ((type == 2u || type == 3u) && !NJ_ENABLE_FLOAT) return 0;
        if (b->local >= m->max_locals ||
            (unsigned)slots > (unsigned)m->max_locals - b->local) return 0;
        if (b->local * (unsigned)M_SLOT_BYTES + (slots == 2 ? 8u : 0u) > 32767u)
            return 0;
        b->need = op >= 0x36u ? slots : 0;
        b->change = op >= 0x36u ? -slots : slots;
        return 1;
    }

    switch (op) {
    case 0x00: return 1; /* nop */
    case 0x01:
    case 0x02: case 0x03: case 0x04: case 0x05:
    case 0x06: case 0x07: case 0x08:
        b->immediate = op == 0x01u ? 0 : (int)op - 3;
        b->change = 1;
        return 1;
    case 0x09: case 0x0a:
        if (!NJ_ENABLE_LONG) return 0;
        b->immediate = (int)op - 9;
        b->change = 2;
        return 1;
    case 0x0b: case 0x0c: case 0x0d:
        if (!NJ_ENABLE_FLOAT) return 0;
        b->immediate = op == 0x0bu ? 0 :
                       (op == 0x0cu ? 0x3f800000 : 0x40000000);
        b->change = 1;
        return 1;
    case 0x0e: case 0x0f:
        if (!NJ_ENABLE_FLOAT || !NJ_ENABLE_LONG) return 0;
        b->immediate = op == 0x0eu ? 0 : 0x3ff00000;
        b->change = 2;
        return 1;
    case 0x10:
        if (left < 2u) return 0;
        b->length = 2u;
        b->immediate = mips_s8(code[1]);
        b->change = 1;
        return 1;
    case 0x11:
        if (left < 3u) return 0;
        b->length = 3u;
        b->immediate = mips_s16(((unsigned)code[1] << 8) | code[2]);
        b->change = 1;
        return 1;
    case 0x12: case 0x13: {
        nj_u4 bits;
        unsigned index;
        b->length = op == 0x12u ? 2u : 3u;
        if (left < b->length) return 0;
        index = op == 0x12u ? code[1] : ((unsigned)code[1] << 8) | code[2];
        if (!nj_jit_numeric_constant(m, index, &bits)) return 0;
        b->immediate = (nj_s4)bits;
        b->change = 1;
        return 1;
    }
    case 0x2e: /* iaload */
    case 0x32: case 0x33: case 0x34: case 0x35: /* aaload/baload/caload/saload */
        if (!vm) return 0;
        b->need = 2;
        b->change = -1;
        b->guarding = 1;
        return 1;
    case 0x4f: case 0x54: case 0x55: case 0x56: /* iastore/bastore/castore/sastore */
        if (!vm) return 0;
        b->need = 3;
        b->change = -3;
        b->guarding = 1;
        return 1;
    case 0x57: case 0x58: /* pop/pop2 */
        b->need = op == 0x57u ? 1 : 2;
        b->change = -b->need;
        return 1;
    case 0x59: case 0x5c: /* dup/dup2 */
        b->need = op == 0x59u ? 1 : 2;
        b->change = b->need;
        return 1;
    case 0x5f: /* swap */
        b->need = 2;
        return 1;
    case 0x60: case 0x64: /* iadd/isub */
    case 0x78: case 0x7a: case 0x7c: /* ishl/ishr/iushr */
    case 0x7e: case 0x80: case 0x82: /* iand/ior/ixor */
    case 0x68: /* imul */
        b->need = 2;
        b->change = -1;
        return 1;
    case 0x6c: case 0x70: /* idiv/irem */
        b->need = 2;
        b->change = -1;
        b->guarding = 1;
        return 1;
    case 0x74: case 0x91: case 0x92: case 0x93: /* ineg/i2b/i2c/i2s */
        b->need = 1;
        return 1;
    case 0x84: /* iinc */
        if (b->local >= m->max_locals ||
            b->local * (unsigned)M_SLOT_BYTES > 32767u) return 0;
        b->length = wide ? 6u : 3u;
        if (left < b->length) return 0;
        b->immediate = wide ? mips_s16(((unsigned)code[4] << 8) | code[5]) :
                              mips_s8(code[2]);
        return 1;
    case 0xb4: case 0xb5: {
        unsigned index;
        int is_put = op == 0xb5u;
        if (left < 3u) return 0;
        b->length = 3u;
        index = ((unsigned)code[1] << 8) | code[2];
        b->field = mips_field_operand(vm, m, index);
        if (!b->field) return 0;
        if (is_put) {
            b->need = 1 + (int)b->field->width;
            b->change = -b->need;
        } else {
            b->need = 1;
            b->change = b->field->width == 2u ? 1 : 0;
        }
        b->guarding = 1;
        return 1;
    }
    case 0xb2: case 0xb3: {
        unsigned index;
        int is_put = op == 0xb3u;
        if (left < 3u) return 0;
        b->length = 3u;
        index = ((unsigned)code[1] << 8) | code[2];
        if (!mips_static_operand(vm, m, index, b)) return 0;
        if (is_put) {
            b->need = (int)b->field->width;
            b->change = -b->need;
        } else {
            b->need = 0;
            b->change = (int)b->field->width;
        }
        b->guarding = b->static_guard;
        return 1;
    }
    case 0xbe: /* arraylength */
        if (!vm) return 0;
        b->need = 1;
        b->guarding = 1;
        return 1;
    case 0x99: case 0x9a: case 0x9b: case 0x9c:
    case 0x9d: case 0x9e:
    case 0xc6: case 0xc7: /* if<cond> / ifnull / ifnonnull */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = mips_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 1;
        b->change = -1;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0x9f: case 0xa0: case 0xa1: case 0xa2:
    case 0xa3: case 0xa4:
    case 0xa5: case 0xa6: /* if_icmp* / if_acmp* */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = mips_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 2;
        b->change = -2;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0xa7: /* goto */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = mips_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->branch = 2;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    default:
        return 0;
    }
}

/* ---- emission -------------------------------------------------------- */

static void mips_load_base(mips_writer *w, int slot_off)
{
    mips_load(w, M_T0, M_SP_ARG, slot_off);
    mips_forget_memory(w);
}

static void mips_field_load(mips_writer *w, const nj_field *f, int top,
                            unsigned fault)
{
    unsigned base = M_T0;
    mips_load_base(w, top - M_SLOT_BYTES);
    mips_guard_zero(w, base, fault);
    switch (f->ptype) {
    case NJ_PT_BOOLEAN:
    case NJ_PT_BYTE:
        mips_load_mem(w, 0x20u, M_T1, base, (int)f->offset); /* lb */
        break;
    case NJ_PT_CHAR:
        mips_load_mem(w, 0x25u, M_T1, base, (int)f->offset); /* lhu */
        break;
    case NJ_PT_SHORT:
        mips_load_mem(w, 0x21u, M_T1, base, (int)f->offset); /* lh */
        break;
    default:
        mips_load_mem(w, 0x23u, M_T1, base, (int)f->offset); /* lw */
        break;
    }
    if (f->width == 2u) {
        mips_store_w(w, M_T1, M_SP_ARG, top - M_SLOT_BYTES);
        mips_load_mem(w, 0x23u, M_T1, base, (int)f->offset + 4);
        mips_store_w(w, M_T1, M_SP_ARG, top - 4);
        mips_store_w(w, M_ZERO, M_SP_ARG, top);
    } else {
        mips_store_w(w, M_T1, M_SP_ARG, top - M_SLOT_BYTES);
    }
}

static void mips_static_prepare(mips_writer *w, const mips_bytecode *b,
                                unsigned fault)
{
    if (!b->static_guard || !b->field || !b->field->owner) return;
    mips_li(w, M_T0, (nj_s4)(uintptr_t)b->field->owner);
    mips_load_mem(w, 0x24u, M_T1, M_T0, (int)offsetof(nj_class, state)); /* lbu */
    mips_addiu(w, M_T1, M_T1, -(int)NJ_CLASS_READY);
    mips_guard_nonzero(w, M_T1, fault);
}

static void mips_static_addr(mips_writer *w, nj_vm *vm, const nj_field *f)
{
    mips_li(w, M_T0, (nj_s4)(uintptr_t)&vm->statics[f->offset]);
    mips_forget_memory(w);
}

static void mips_array_addr(mips_writer *w, int array_slot, int index_slot,
                            unsigned shift, int lo, int hi, unsigned fault)
{
    mips_load_base(w, array_slot);
    mips_guard_zero(w, M_T0, fault);
    mips_load(w, M_T1, M_SP_ARG, index_slot);
    mips_load_mem(w, 0x24u, M_T2, M_T0, M_OBJ_KIND);   /* lbu kind */
    mips_addiu(w, M_T2, M_T2, -(int)NJ_OBJ_ARRAY);
    mips_guard_nonzero(w, M_T2, fault);
    mips_load_mem(w, 0x23u, M_T2, M_T0, M_OBJ_LENGTH); /* lw length */
    mips_guard_geu(w, M_T1, M_T2, M_FIX_FAULT, fault);
    mips_load_mem(w, 0x25u, M_T2, M_T0, M_OBJ_AFLAGS); /* lhu aflags */
    mips_addiu(w, M_T2, M_T2, -lo);
    if (lo == hi) {
        mips_guard_nonzero(w, M_T2, fault);
    } else {
        mips_li(w, M_T3, hi - lo + 1);
        mips_guard_geu(w, M_T2, M_T3, M_FIX_FAULT, fault);
    }
    mips_load_mem(w, 0x23u, M_T0, M_T0, M_OBJ_DATA);   /* lw u.bytes */
    if (shift != 0u) {
        mips_r(w, 0u, M_T1, M_T1, shift, 0x00u);       /* sll t1, t1, shift */
        mips_result(w, M_T1, 0, 0u);
    }
    mips_addu(w, M_T0, M_T0, M_T1);
}

static void mips_emit_binary(mips_writer *w, unsigned op, unsigned rd,
                             unsigned lhs, unsigned rhs)
{
#if NJ_JIT_MIPS32_REG_CACHE
    nj_u4 a, b, val = 0u;
    if (mips_constant(w, lhs, &a) && mips_constant(w, rhs, &b)) {
        int folded = 1;
        switch (op) {
        case 0x60: val = a + b; break;
        case 0x64: val = a - b; break;
        case 0x68: val = a * b; break;
        case 0x78: val = a << (b & 31u); break;
        case 0x7a: val = mips_sar(a, b); break;
        case 0x7c: val = a >> (b & 31u); break;
        case 0x7e: val = a & b; break;
        case 0x80: val = a | b; break;
        case 0x82: val = a ^ b; break;
        default: folded = 0; break;
        }
        if (folded) {
            mips_li(w, rd, (nj_s4)val);
            return;
        }
    }
#endif
    switch (op) {
    case 0x60: mips_r(w, lhs, rhs, rd, 0u, 0x21u); break; /* addu */
    case 0x64: mips_r(w, lhs, rhs, rd, 0u, 0x23u); break; /* subu */
    case 0x68:
        mips_r(w, lhs, rhs, 0u, 0u, 0x18u);               /* mult lhs, rhs */
        mips_r(w, 0u, 0u, rd, 0u, 0x12u);                 /* mflo rd */
        break;
    case 0x78: mips_r(w, rhs, lhs, rd, 0u, 0x04u); break; /* sllv rd, lhs, rhs */
    case 0x7a: mips_r(w, rhs, lhs, rd, 0u, 0x07u); break; /* srav rd, lhs, rhs */
    case 0x7c: mips_r(w, rhs, lhs, rd, 0u, 0x06u); break; /* srlv rd, lhs, rhs */
    case 0x7e: mips_r(w, lhs, rhs, rd, 0u, 0x24u); break; /* and */
    case 0x80: mips_r(w, lhs, rhs, rd, 0u, 0x25u); break; /* or */
    case 0x82: mips_r(w, lhs, rhs, rd, 0u, 0x26u); break; /* xor */
    default: w->failed = 1; return;
    }
    mips_result(w, rd, 0, 0u);
}

static void mips_emit(nj_vm *vm, mips_writer *w, const mips_bytecode *b,
                      int delta, unsigned fault)
{
    unsigned op = b->op;
    int top = delta * M_SLOT_BYTES;
    int local = (int)b->local * M_SLOT_BYTES;
    unsigned push = M_T0, lhs = M_T0, rhs = M_T1;
#if NJ_JIT_MIPS32_REG_CACHE
    if (mips_at(w, M_T0, M_SP_ARG, top - M_SLOT_BYTES)) push = M_T1;
#endif
    if (op >= 0x15u && op <= 0x19u) {
        if (b->change == 2) {
            mips_copy_slot(w, M_SP_ARG, top, M_LOCALS_ARG, local);
            mips_store_w(w, M_ZERO, M_SP_ARG, top + M_SLOT_BYTES);
        } else {
            mips_load(w, push, M_LOCALS_ARG, local);
            mips_store_w(w, push, M_SP_ARG, top);
        }
        return;
    }
    if (op >= 0x36u && op <= 0x3au) {
        if (b->need == 2) {
            mips_copy_slot(w, M_LOCALS_ARG, local, M_SP_ARG, top - 16);
            mips_store_w(w, M_ZERO, M_LOCALS_ARG, local + M_SLOT_BYTES);
        } else {
            mips_load(w, M_T0, M_SP_ARG, top - M_SLOT_BYTES);
            mips_store_w(w, M_T0, M_LOCALS_ARG, local);
        }
        return;
    }
    switch (op) {
    case 0x00: case 0x57: case 0x58:
        return;
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05:
    case 0x06: case 0x07: case 0x08: case 0x0b: case 0x0c: case 0x0d:
    case 0x10: case 0x11: case 0x12: case 0x13:
        mips_li(w, push, (nj_s4)b->immediate);
        mips_store_w(w, push, M_SP_ARG, top);
        return;
    case 0x09: case 0x0a:
        mips_li(w, M_T0, (nj_s4)b->immediate);
        mips_store_w(w, M_T0, M_SP_ARG, top);
        mips_store_w(w, M_ZERO, M_SP_ARG, top + 4);
        mips_store_w(w, M_ZERO, M_SP_ARG, top + M_SLOT_BYTES);
        return;
    case 0x0e: case 0x0f:
        mips_li(w, M_T0, (nj_s4)b->immediate);
        mips_store_w(w, M_ZERO, M_SP_ARG, top);
        mips_store_w(w, M_T0, M_SP_ARG, top + 4);
        mips_store_w(w, M_ZERO, M_SP_ARG, top + M_SLOT_BYTES);
        return;
    case 0x59:
        mips_copy_slot(w, M_SP_ARG, top, M_SP_ARG, top - M_SLOT_BYTES);
        return;
    case 0x5c:
        mips_copy_slot(w, M_SP_ARG, top, M_SP_ARG, top - 16);
        mips_copy_slot(w, M_SP_ARG, top + M_SLOT_BYTES, M_SP_ARG, top - 8);
        return;
    case 0x5f:
        mips_load(w, M_T0, M_SP_ARG, top - 8);
        mips_load(w, M_T1, M_SP_ARG, top - 16);
        mips_store_w(w, M_T0, M_SP_ARG, top - 16);
        mips_store_w(w, M_T1, M_SP_ARG, top - 8);
        mips_load(w, M_T0, M_SP_ARG, top - 4);
        mips_load(w, M_T1, M_SP_ARG, top - 12);
        mips_store_w(w, M_T0, M_SP_ARG, top - 12);
        mips_store_w(w, M_T1, M_SP_ARG, top - 4);
        return;
    case 0x84:
        mips_load(w, M_T0, M_LOCALS_ARG, local);
        if (mips_imm16(b->immediate)) {
            mips_addiu(w, M_T0, M_T0, b->immediate);
        } else {
            mips_li(w, M_T1, (nj_s4)b->immediate);
            mips_addu(w, M_T0, M_T0, M_T1);
        }
        mips_store_w(w, M_T0, M_LOCALS_ARG, local);
        return;
    case 0x74:
        mips_load(w, M_T0, M_SP_ARG, top - 8);
        mips_subu(w, M_T0, M_ZERO, M_T0);
        mips_store_w(w, M_T0, M_SP_ARG, top - 8);
        return;
    case 0x91: case 0x92: case 0x93: {
        unsigned shift = (op == 0x91u) ? 24u : 16u;
        mips_load(w, M_T0, M_SP_ARG, top - 8);
        mips_r(w, 0u, M_T0, M_T0, shift, 0x00u); /* sll */
        mips_r(w, 0u, M_T0, M_T0, shift, (op == 0x92u) ? 0x02u : 0x03u); /* srl/sra */
        mips_result(w, M_T0, 0, 0u);
        mips_store_w(w, M_T0, M_SP_ARG, top - 8);
        return;
    }
    case 0x6c: case 0x70:
        mips_load(w, M_T1, M_SP_ARG, top - 8);
        mips_guard_zero(w, M_T1, fault);
        mips_load(w, M_T0, M_SP_ARG, top - 16);
        /* DIV overflow is unpredictable on MIPS; let the interpreter handle
           Java's INT_MIN / -1 and INT_MIN % -1 rules. */
        mips_li(w, M_T2, (nj_s4)-1);
        mips_branch_raw(w, 0x04u, M_T1, M_T2, M_FIX_FAULT, fault);
        mips_r(w, M_T0, M_T1, 0u, 0u, 0x1au); /* div zero, t0, t1 */
        mips_r(w, 0u, 0u, M_T0, 0u, (op == 0x6cu) ? 0x12u : 0x10u); /* mflo / mfhi */
        mips_result(w, M_T0, 0, 0u);
        mips_store_w(w, M_T0, M_SP_ARG, top - 16);
        return;
    case 0x2e: case 0x32: case 0x33: case 0x34: case 0x35: {
        unsigned ld_op = 0x23u; /* lw */
        unsigned shift = 2u;
        int lo = (int)NJ_ARRAY_T_INT, hi = lo;
        switch (op) {
        case 0x32: lo = hi = (int)NJ_ARRAY_T_REF; break;
        case 0x33: lo = (int)NJ_ARRAY_T_BOOLEAN; hi = (int)NJ_ARRAY_T_BYTE;
                   ld_op = 0x20u; shift = 0u; break; /* lb */
        case 0x34: lo = hi = (int)NJ_ARRAY_T_CHAR; ld_op = 0x25u; shift = 1u; break; /* lhu */
        case 0x35: lo = hi = (int)NJ_ARRAY_T_SHORT; ld_op = 0x21u; shift = 1u; break; /* lh */
        default: break;
        }
        mips_array_addr(w, top - 16, top - M_SLOT_BYTES, shift, lo, hi, fault);
        if (op == 0x33u) {
            unsigned skip;
            mips_load_mem(w, ld_op, M_T1, M_T0, 0);
            skip = mips_emit_skip_nonzero(w, M_T2);
            mips_r(w, M_ZERO, M_T1, M_T1, 0u, 0x2bu); /* sltu t1, 0, t1 */
            mips_result(w, M_T1, 0, 0u);
            if (!w->failed) {
                mips_patch_branch(w->buf, &w->fixups[skip], w->used, &w->failed);
            }
            w->load_reg = -1;
            mips_store_w(w, M_T1, M_SP_ARG, top - 16);
        } else {
            mips_load_mem(w, ld_op, M_T2, M_T0, 0);
            mips_store_w(w, M_T2, M_SP_ARG, top - 16);
        }
        return;
    }
    case 0x4f: case 0x54: case 0x55: case 0x56: {
        unsigned st_op = 0x2bu; /* sw */
        unsigned shift = 2u;
        int lo = (int)NJ_ARRAY_T_INT, hi = lo;
        switch (op) {
        case 0x54: lo = (int)NJ_ARRAY_T_BOOLEAN; hi = (int)NJ_ARRAY_T_BYTE;
                   st_op = 0x28u; shift = 0u; break; /* sb */
        case 0x55: lo = hi = (int)NJ_ARRAY_T_CHAR; st_op = 0x29u; shift = 1u; break; /* sh */
        case 0x56: lo = hi = (int)NJ_ARRAY_T_SHORT; st_op = 0x29u; shift = 1u; break; /* sh */
        default: break;
        }
        mips_array_addr(w, top - 24, top - 16, shift, lo, hi, fault);
        mips_load(w, M_T2, M_SP_ARG, top - M_SLOT_BYTES);
        mips_store_mem(w, st_op, M_T2, M_T0, 0);
        return;
    }
    case 0xbe:
        mips_load_base(w, top - M_SLOT_BYTES);
        mips_guard_zero(w, M_T0, fault);
        mips_load_mem(w, 0x23u, M_T1, M_T0, M_OBJ_LENGTH);
        mips_store_w(w, M_T1, M_SP_ARG, top - M_SLOT_BYTES);
        return;
    case 0xb2: {
        const nj_field *f = b->field;
        if (!f || !vm) {
            w->failed = 1;
            return;
        }
        mips_static_prepare(w, b, fault);
        mips_static_addr(w, vm, f);
        if (f->width == 2u) {
            mips_load_mem(w, 0x23u, M_T1, M_T0, 0);
            mips_store_w(w, M_T1, M_SP_ARG, top);
            mips_load_mem(w, 0x23u, M_T1, M_T0, 4);
            mips_store_w(w, M_T1, M_SP_ARG, top + 4);
            mips_store_w(w, M_ZERO, M_SP_ARG, top + M_SLOT_BYTES);
        } else {
            unsigned ld_op = 0x23u;
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) ld_op = 0x20u;
            else if (f->ptype == NJ_PT_CHAR) ld_op = 0x25u;
            else if (f->ptype == NJ_PT_SHORT) ld_op = 0x21u;
            mips_load_mem(w, ld_op, M_T1, M_T0, 0);
            mips_store_w(w, M_T1, M_SP_ARG, top);
        }
        return;
    }
    case 0xb3: {
        const nj_field *f = b->field;
        int value_slot;
        if (!f || !vm) {
            w->failed = 1;
            return;
        }
        value_slot = top - (int)f->width * M_SLOT_BYTES;
        mips_static_prepare(w, b, fault);
        mips_static_addr(w, vm, f);
        if (f->width == 2u) {
            mips_load(w, M_T1, M_SP_ARG, value_slot);
            mips_store_mem(w, 0x2bu, M_T1, M_T0, 0);
            mips_load(w, M_T1, M_SP_ARG, value_slot + 4);
            mips_store_mem(w, 0x2bu, M_T1, M_T0, 4);
        } else {
            unsigned st_op = 0x2bu;
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) st_op = 0x28u;
            else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) st_op = 0x29u;
            mips_load(w, M_T1, M_SP_ARG, value_slot);
            mips_store_mem(w, st_op, M_T1, M_T0, 0);
        }
        return;
    }
    case 0xb4:
        if (!b->field) {
            w->failed = 1;
            return;
        }
        mips_field_load(w, b->field, top, fault);
        return;
    case 0xb5: {
        const nj_field *f = b->field;
        int value_slot, receiver_slot;
        if (!f) {
            w->failed = 1;
            return;
        }
        value_slot = top - (int)f->width * M_SLOT_BYTES;
        receiver_slot = value_slot - M_SLOT_BYTES;
        mips_load_base(w, receiver_slot);
        mips_guard_zero(w, M_T0, fault);
        if (f->width == 2u) {
            mips_load(w, M_T1, M_SP_ARG, value_slot);
            mips_store_mem(w, 0x2bu, M_T1, M_T0, (int)f->offset);
            mips_load(w, M_T1, M_SP_ARG, value_slot + 4);
            mips_store_mem(w, 0x2bu, M_T1, M_T0, (int)f->offset + 4);
        } else {
            unsigned st_op = 0x2bu;
            mips_load(w, M_T1, M_SP_ARG, value_slot);
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) st_op = 0x28u;
            else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) st_op = 0x29u;
            mips_store_mem(w, st_op, M_T1, M_T0, (int)f->offset);
        }
        return;
    }
    case 0x60: case 0x64: case 0x68:
    case 0x78: case 0x7a: case 0x7c:
    case 0x7e: case 0x80: case 0x82:
        break;
    default:
        w->failed = 1;
        return;
    }
#if NJ_JIT_MIPS32_REG_CACHE
    if (mips_at(w, M_T0, M_SP_ARG, top - 8)) {
        lhs = M_T1;
        rhs = M_T0;
    }
#endif
    mips_load(w, lhs, M_SP_ARG, top - 16);
    mips_load(w, rhs, M_SP_ARG, top - 8);
    mips_emit_binary(w, op, M_T0, lhs, rhs);
    mips_store_w(w, M_T0, M_SP_ARG, top - 16);
}

/* ---- block assembly -------------------------------------------------- */

enum {
    M_BR_NONE = 0u,
    M_BR_INTERNAL = 1u,
    M_BR_EXIT = 2u,
    M_BR_BACK = 3u,
    M_NO_FAULT = 0xffu
};

typedef struct mips_scan {
    mips_bytecode ins[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u4 pcs[NJ_JIT_MAX_BLOCK_INSNS];
    int delta[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u1 label[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u1 br_kind[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u2 br_target[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u1 fault_of[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u1 fault_completed[NJ_JIT_MAX_FAULTS];
    nj_u4 jump_insn[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u4 jump_target[NJ_JIT_MAX_BLOCK_INSNS];
    int jump_delta[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u1 jump_back[NJ_JIT_MAX_BLOCK_INSNS];
    unsigned n;
    unsigned njumps;
    nj_u4 start;
    nj_u4 end;
    int final_delta;
    int min_stack;
    int max_growth;
    int loop;
    unsigned budget_exit;
    nj_jit_block block;
} mips_scan;

static int mips_scan_build(nj_vm *vm, const nj_method *m, nj_u4 pc,
                           mips_scan *s)
{
    nj_u4 pos = pc;
    int depth = 0, min_stack = 0, max_growth = 0;
    unsigned n = 0u, njumps = 0u, nfaults = 0u, i;
    int loop = 0;
    int fallthrough = 1;

    memset(s, 0, sizeof(*s));
    s->start = pc;
    while (pos < m->code_len && n < NJ_JIT_MAX_BLOCK_INSNS) {
        mips_bytecode b;
        int delta, required, growth;
        int reachable = fallthrough;

        if (!mips_decode(vm, m, pos, &b)) break;
        for (i = 0u; i < njumps; ++i) {
            if (!s->jump_back[i] && s->jump_target[i] == pos) {
                if (reachable && s->jump_delta[i] != depth) return 0;
                depth = s->jump_delta[i];
                reachable = 1;
            }
        }
        /* goto has no fallthrough.  Still decode dead instructions for
         * alignment and the window limit, but they contribute no stack
         * effects, guards or outgoing edges. */
        if (!reachable) b = (mips_bytecode){ .length = b.length };
        fallthrough = reachable && b.branch != 2;
        if (b.guarding && nfaults >= NJ_JIT_MAX_FAULTS) break;
        /* A throwing division may not follow mutations: the interpreter has
         * to observe the incoming stack when it re-executes the instruction. */
        if ((b.op == 0x6cu || b.op == 0x70u) && n != 0u) break;
        delta = depth + b.change;
        required = b.need - depth;
        if (required < min_stack) required = min_stack;
        growth = delta > max_growth ? delta : max_growth;
        if (required + growth > (int)m->max_stack) break;

        s->ins[n] = b;
        s->pcs[n] = pos;
        s->delta[n] = depth;
        if (b.branch != 0) {
            if (njumps >= NJ_JIT_MAX_BLOCK_INSNS) return 0;
            if (b.target < pos) {
                if (b.target != s->start || delta != 0) {
                    if (n > 0u) break;
                    return 0;
                }
                s->jump_back[njumps] = 1u;
                loop = 1;
            } else if (b.target == pos) {
                if (n > 0u) break;
                return 0;
            } else {
                s->jump_back[njumps] = 0u;
            }
            s->jump_insn[njumps] = n;
            s->jump_target[njumps] = b.target;
            s->jump_delta[njumps] = delta;
            njumps++;
        }
        if (b.guarding) {
            s->fault_of[n] = (nj_u1)nfaults;
            s->fault_completed[nfaults] = (nj_u1)n;
            nfaults++;
        } else {
            s->fault_of[n] = M_NO_FAULT;
        }
        n++;
        pos = (nj_u4)(pos + b.length);
        depth = delta;
        min_stack = required;
        max_growth = growth;
        if (b.op == 0x6cu || b.op == 0x70u) break;
        if (b.branch == 2 && b.target < pos) break;
    }
    if (n == 0u) return 0;

    s->n = n;
    s->end = pos;
    s->final_delta = depth;
    s->min_stack = min_stack;
    s->max_growth = max_growth;
    s->njumps = njumps;
    s->loop = loop;
    s->budget_exit = 0xffffu;

    s->block.exits[0].pc_off = (nj_u2)(s->end - s->start);
    s->block.exits[0].sp_delta = (nj_s2)s->final_delta;
    s->block.nexits = 1u;

    for (i = 0u; i < njumps; ++i) {
        unsigned insn = s->jump_insn[i];
        if (s->jump_back[i]) {
            s->br_kind[insn] = (nj_u1)M_BR_BACK;
            s->label[0] = 1u;
            continue;
        }
        if (s->jump_target[i] >= s->end) {
            int exit = nj_jit_record_exit(&s->block, s->start,
                                          s->jump_target[i], s->jump_delta[i]);
            if (exit < 0) return 0;
            s->br_kind[insn] = (nj_u1)M_BR_EXIT;
            s->br_target[insn] = (nj_u2)exit;
        } else {
            unsigned k;
            int found = 0;
            for (k = 0u; k < n; ++k) {
                if (s->pcs[k] == s->jump_target[i]) {
                    s->label[k] = 1u;
                    s->br_kind[insn] = (nj_u1)M_BR_INTERNAL;
                    s->br_target[insn] = (nj_u2)k;
                    found = 1;
                    break;
                }
            }
            if (!found) return 0;
        }
    }
    if (loop) {
        int exit = nj_jit_record_exit(&s->block, s->start, s->start, 0);
        if (exit < 0) return 0;
        s->budget_exit = (unsigned)exit;
        s->label[0] = 1u;
    }
    for (i = 0u; i < n; ++i) {
        if (s->fault_of[i] != M_NO_FAULT &&
            !nj_jit_record_fault(&s->block, s->start, s->pcs[i],
                                 s->delta[i])) {
            return 0;
        }
    }
    s->block.next_pc = s->end;
    s->block.insns = n;
    s->block.stack_delta = s->final_delta;
    s->block.min_stack = min_stack;
    s->block.max_growth = max_growth;
    s->block.nfaults = (nj_u1)nfaults;
    s->block.loop = (nj_u1)(loop ? 1u : 0u);
    s->block.size = 0u;
    return 1;
}

static void mips_emit_branch(mips_writer *w, const mips_scan *s, unsigned insn)
{
    const mips_bytecode *b = &s->ins[insn];
    int top = s->delta[insn] * M_SLOT_BYTES;
    unsigned kind, target;

    if (s->br_kind[insn] == M_BR_BACK) {
        kind = M_FIX_LABEL;
        target = 0u;
    } else if (s->br_kind[insn] == M_BR_INTERNAL) {
        kind = M_FIX_LABEL;
        target = s->br_target[insn];
    } else {
        kind = M_FIX_EXIT;
        target = s->br_target[insn];
    }

    if (b->branch == 2) {
        mips_branch_raw(w, 0x04u, M_ZERO, M_ZERO, kind, target); /* b target */
        return;
    }
    if (b->need == 2) {
        mips_load(w, M_T0, M_SP_ARG, top - 2 * M_SLOT_BYTES);
        mips_load(w, M_T1, M_SP_ARG, top - M_SLOT_BYTES);
    } else {
        mips_load(w, M_T0, M_SP_ARG, top - M_SLOT_BYTES);
    }

    switch (b->op) {
    case 0x99: case 0xc6:
        mips_branch_raw(w, 0x04u, M_T0, M_ZERO, kind, target); break; /* beq */
    case 0x9a: case 0xc7:
        mips_branch_raw(w, 0x05u, M_T0, M_ZERO, kind, target); break; /* bne */
    case 0x9b:
        mips_branch_raw(w, 0x01u, M_T0, 0u, kind, target); break;     /* bltz */
    case 0x9c:
        mips_branch_raw(w, 0x01u, M_T0, 1u, kind, target); break;     /* bgez */
    case 0x9d:
        mips_branch_raw(w, 0x07u, M_T0, 0u, kind, target); break;     /* bgtz */
    case 0x9e:
        mips_branch_raw(w, 0x06u, M_T0, 0u, kind, target); break;     /* blez */
    case 0x9f: case 0xa5:
        mips_branch_raw(w, 0x04u, M_T0, M_T1, kind, target); break;   /* beq */
    case 0xa0: case 0xa6:
        mips_branch_raw(w, 0x05u, M_T0, M_T1, kind, target); break;   /* bne */
    case 0xa1: /* if_icmplt: t0 < t1 */
        mips_r(w, M_T0, M_T1, M_T6, 0u, 0x2au);
        mips_branch_raw(w, 0x05u, M_T6, M_ZERO, kind, target);
        break;
    case 0xa2: /* if_icmpge: t0 >= t1 */
        mips_r(w, M_T0, M_T1, M_T6, 0u, 0x2au);
        mips_branch_raw(w, 0x04u, M_T6, M_ZERO, kind, target);
        break;
    case 0xa3: /* if_icmpgt: t1 < t0 */
        mips_r(w, M_T1, M_T0, M_T6, 0u, 0x2au);
        mips_branch_raw(w, 0x05u, M_T6, M_ZERO, kind, target);
        break;
    case 0xa4: /* if_icmple: t1 >= t0 */
        mips_r(w, M_T1, M_T0, M_T6, 0u, 0x2au);
        mips_branch_raw(w, 0x04u, M_T6, M_ZERO, kind, target);
        break;
    default:
        w->failed = 1;
        break;
    }
}

static int mips_emit_block(nj_vm *vm, mips_writer *w, const mips_scan *s,
                           nj_size capacity)
{
    const nj_jit_block *block = &s->block;
    nj_size label_at[NJ_JIT_MAX_BLOCK_INSNS];
    nj_size exit_at[NJ_JIT_MAX_EXITS];
    nj_size fault_at[NJ_JIT_MAX_FAULTS];
    nj_size reserve;
    unsigned i;

    for (i = 0u; i < (unsigned)NJ_JIT_MAX_BLOCK_INSNS; ++i) {
        label_at[i] = M_NO_LABEL;
    }
    /*
     * Exact epilogue reservation: with a bytecode counter each exit is two
     * shifts, an optional exit-index ori, and a return (16 bytes, plus 4 for
     * every exit after the first); each fault is wide-li + or + return (20).
     * Without the counter each exit/fault is wide-li + return (16).  The
     * final count/load flush is part of the main stream below, so this is an
     * exact bound and a block compiles at a capacity equal to its own size.
     */
    if (s->njumps != 0u) {
        reserve = (nj_size)16u * (nj_size)block->nexits;
        if (block->nexits != 0u) {
            reserve += (nj_size)4u * ((nj_size)block->nexits - 1u);
        }
        reserve += (nj_size)20u * (nj_size)block->nfaults;
    } else {
        reserve = (nj_size)16u *
                  ((nj_size)block->nexits + (nj_size)block->nfaults);
    }
    if (capacity <= reserve + 8u) return 0;
    if (w->used > capacity - reserve) return 0;
    w->capacity = capacity - reserve;

    if (s->njumps != 0u) {
        w->counter = 1;
        mips_li(w, M_V1, 0);
    }
    w->loop = s->loop ? 1 : 0;
    if (s->loop) {
        mips_li(w, M_T4, (nj_s4)s->n);
        mips_guard_ltu(w, M_A2, M_T4, M_FIX_EXIT, s->budget_exit);
        mips_addiu(w, M_A2, M_A2, -(int)s->n);
    }

    for (i = 0u; i < s->n; ++i) {
        if (s->label[i]) {
            mips_flush_count(w);
            mips_flush_load(w);
            w->hilo_cooldown = 0;
        }
        if (i == 0u && s->loop != 0) {
            label_at[0] = w->used;
            mips_guard_ltu(w, M_A2, M_V1, M_FIX_EXIT, s->budget_exit);
            mips_forget_values(w);
        } else if (s->label[i]) {
            label_at[i] = w->used;
            mips_forget_values(w);
        }
        if (s->ins[i].branch != 0) {
            if (w->counter) ++w->pending;
            mips_flush_count(w);
            mips_emit_branch(w, s, i);
        } else {
            unsigned fault = s->fault_of[i] == M_NO_FAULT ?
                             0u : (unsigned)s->fault_of[i];
            if (s->ins[i].guarding) mips_flush_count(w);
            mips_emit(vm, w, &s->ins[i], s->delta[i], fault);
            if (w->counter) ++w->pending;
        }
        if (w->failed) return 0;
    }

    mips_flush_count(w);
    mips_flush_load(w);
    if (w->failed) return 0;
    w->capacity = capacity;

    for (i = 0u; i < (unsigned)block->nexits; ++i) {
        exit_at[i] = w->used;
        w->load_reg = -1;
        w->hilo_cooldown = 0;
        if (w->counter) {
            mips_r(w, 0u, M_V1, M_V0, NJ_JIT_EXIT_SHIFT, 0x00u); /* sll */
            if (i != 0u) {
                mips_i(w, 0x0du, M_V0, M_V0, (int)i, 0, -1); /* ori */
            }
        } else {
            mips_li_wide(w, M_V0,
                         ((nj_u4)block->insns << NJ_JIT_EXIT_SHIFT) |
                         (nj_u4)i);
        }
        mips_ret(w);
    }
    for (i = 0u; i < (unsigned)block->nfaults; ++i) {
        fault_at[i] = w->used;
        w->load_reg = -1;
        w->hilo_cooldown = 0;
        if (w->counter) {
            mips_li_wide(w, M_T5,
                         (nj_u4)NJ_JIT_FAULT_BIT |
                         ((nj_u4)i << NJ_JIT_FAULT_INDEX_SHIFT));
            mips_r(w, M_T5, M_V1, M_V0, 0u, 0x25u); /* or v0, t5, v1 */
        } else {
            mips_li_wide(w, M_V0,
                         (nj_u4)mips_fault_word(i,
                             (nj_u4)s->fault_completed[i]));
        }
        mips_ret(w);
    }
    if (w->failed) return 0;

    for (i = 0u; i < w->nfixups; ++i) {
        const mips_fixup *f = &w->fixups[i];
        nj_size target;
        if (f->kind == M_FIX_SKIP) continue;
        if (f->kind == M_FIX_FAULT) {
            if (f->target >= block->nfaults) return 0;
            target = fault_at[f->target];
        } else if (f->kind == M_FIX_EXIT) {
            if (f->target >= block->nexits) return 0;
            target = exit_at[f->target];
        } else if (f->kind == M_FIX_LABEL) {
            if (f->target >= s->n || label_at[f->target] == M_NO_LABEL) {
                return 0;
            }
            target = label_at[f->target];
        } else {
            return 0;
        }
        mips_patch_branch(w->buf, f, target, &w->failed);
        if (w->failed) return 0;
    }
    return 1;
}

typedef struct mips_jit_scratch {
    mips_scan scan;
    mips_writer w;
} mips_jit_scratch;

static int mips_analyze_with(nj_vm *vm, const nj_method *m, nj_u4 pc,
                             nj_jit_block *out, mips_jit_scratch *sc)
{
    if (!mips_scan_build(vm, m, pc, &sc->scan)) return 0;
    *out = sc->scan.block;
    return 1;
}

static M_NOINLINE int mips_analyze_stack(nj_vm *vm, const nj_method *m,
                                         nj_u4 pc, nj_jit_block *out)
{
    mips_jit_scratch sc;
    return mips_analyze_with(vm, m, pc, out, &sc);
}

static int mips_compile_with(nj_vm *vm, const nj_method *m, nj_u4 pc,
                             nj_u1 *buf, nj_size capacity, nj_jit_block *out,
                             mips_jit_scratch *sc)
{
    if (!mips_scan_build(vm, m, pc, &sc->scan)) return 0;
    memset(&sc->w, 0, sizeof(sc->w));
    sc->w.buf = buf;
    sc->w.used = 0u;
    sc->w.capacity = capacity;
    sc->w.failed = 0;
    sc->w.nfixups = 0u;
    sc->w.load_reg = -1;
    sc->w.hilo_cooldown = 0;
    if (!mips_emit_block(vm, &sc->w, &sc->scan, capacity)) return 0;
    if (sc->w.used > capacity || sc->w.failed) return 0;
    sc->scan.block.size = sc->w.used;
    *out = sc->scan.block;
    return 1;
}

static M_NOINLINE int mips_compile_stack(nj_vm *vm, const nj_method *m,
                                         nj_u4 pc, nj_u1 *buf,
                                         nj_size capacity,
                                         nj_jit_block *out)
{
    mips_jit_scratch sc;
    return mips_compile_with(vm, m, pc, buf, capacity, out, &sc);
}

int nj_mips32_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc,
                      nj_jit_block *out)
{
    mips_jit_scratch *sc;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!m || !m->code || pc >= m->code_len ||
        sizeof(nj_value) != M_SLOT_BYTES || m->code_len - pc > 0xffffu) {
        return 0;
    }
    sc = (mips_jit_scratch *)nj_jit_scratch(vm, sizeof(*sc));
    if (!sc) {
        if (vm && vm->jit) return 0;
        return mips_analyze_stack(vm, m, pc, out);
    }
    return mips_analyze_with(vm, m, pc, out, sc);
}

int nj_mips32_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                      nj_size capacity, nj_jit_block *out)
{
    mips_jit_scratch *sc;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!m || !m->code || !buf || pc >= m->code_len ||
        sizeof(nj_value) != M_SLOT_BYTES || m->code_len - pc > 0xffffu) {
        return 0;
    }
    if (capacity > NJ_JIT_MAX_CODE_BYTES) capacity = NJ_JIT_MAX_CODE_BYTES;
    sc = (mips_jit_scratch *)nj_jit_scratch(vm, sizeof(*sc));
    if (!sc) {
        if (vm && vm->jit) return 0;
        return mips_compile_stack(vm, m, pc, buf, capacity, out);
    }
    return mips_compile_with(vm, m, pc, buf, capacity, out, sc);
}
#endif /* NJ_ENABLE_JIT */
