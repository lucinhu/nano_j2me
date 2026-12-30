/*
 * Bounded RV32 baseline blocks with guard faults, forward branches and
 * bounded loops.
 *
 * A generated block has the ABI
 *     nj_u4 block(nj_value *incoming_sp, nj_value *locals, nj_u4 budget)
 * and uses only a0/a1/a2/a3 (the argument registers; a1 is untouched, a0
 * carries the result word, a2 the loop admission limit and a3 the completed-
 * bytecode counter), a4/a5 and t2/t3 as scratch, t4/t5 and ft0/ft1.
 * Register-mapped loops also use t0/t1, a6/a7 and t6. The historical
 * RV_T0/RV_T1 identifiers below name a4/a5, not physical x5/x6. The runtime
 * may also pass a fourth argument in a3. Only non-loop blocks with a split
 * exit save it in a6 for a possible tail jump.
 * It never changes the native stack, a callee-saved register, or frame metadata.
 *
 * It returns
 *     (completed << NJ_JIT_EXIT_SHIFT) | exit_index
 * where exit_index selects block->exits[]: 0 is the end of the straight-line
 * window, other exits are taken branches that leave the window and the
 * quantum-budget check at the top of a loop. A guard that can fail at run time
 * (null receiver, array type/length, zero divisor) branches to a per-fault exit
 * that returns
 *     NJ_JIT_FAULT_BIT | (fault_index << 24) | completed
 * before the faulting operation has side effects. The C caller can restore
 * pc/sp and let the interpreter execute that instruction again, raising the
 * Java exception at the original PC. A loop keeps a bytecode counter and verifies
 * `budget - completed >= window size` before every iteration, so native code
 * always returns after at most `budget` bytecodes. See nj_jit_internal.h for
 * the contract.
 *
 * This is a portable encoder, including on a non-RISC-V build host. All target
 * words are emitted explicitly little-endian; no host executable pointer or
 * writable file-scope state is needed.
 */
#include "nj_jit_internal.h"
#include <stddef.h>

#if NJ_ENABLE_JIT

enum {
    /* Both scratch words and both frame bases fit the RVC x8..x15 bank.
     * a4/a5 are caller-saved and unused by this three-argument leaf ABI. */
    RV_ZERO = 0, RV_RA = 1, RV_T0 = 14, RV_T1 = 15, RV_T2 = 7,
    RV_SP_ARG = 10, RV_LOCALS_ARG = 11, RV_A2 = 12, RV_A3 = 13,
    RV_A6 = 16, RV_T3 = 28, RV_T4 = 29, RV_T5 = 30,
    RV_FT0 = 0, RV_FT1 = 1,
    RV_SLOT_BYTES = 8,
    /* Header offsets of nj_object; field payloads follow the header. */
    RV_OBJ_DATA = 4, RV_OBJ_LENGTH = 8, RV_OBJ_KIND = 16, RV_OBJ_AFLAGS = 18
};

/* Byte budget kept free while instructions are emitted: a success return plus
 * one fault exit per allowed fault. The exact return path is shorter; this
 * only reserves capacity so a late rollback is never needed. */
#define RV_EXIT_RESERVE 12u

#if NJ_JIT_RV32_REG_CACHE
/* These describe actual register values, never deferred memory writes. Each
 * register remembers at most one 32-bit memory word and one exact constant. */
typedef struct rv_cached {
    unsigned base;
    int offset;
    int memory;
    int known;
    nj_u4 value;
} rv_cached;

#endif

enum {
    RV_FIX_FAULT = 0u,   /* target is a fault-exit index          */
    RV_FIX_EXIT = 1u,    /* target is a block-exit index          */
    RV_FIX_LABEL = 2u,   /* target is an instruction (label) index */
    RV_FIX_SKIP = 3u,    /* patched immediately to a local offset */
    RV_FIX_RETURN,       /* shared register writeback and return */
    RV_FIX_REJECT        /* untouched frame, zero completed */
};
#define RV_MAX_FIXUPS 192u
#define RV_MAX_LABELS ((unsigned)NJ_JIT_MAX_BLOCK_INSNS + 1u)
#define RV_NO_LABEL ((nj_size)(-1))

typedef struct rv_fixup {
    nj_size at;       /* offset of the branch word inside the buffer */
    nj_u4 word;       /* branch with a zero displacement */
    nj_u1 kind;       /* RV_FIX_* */
    nj_u2 target;     /* fault index, exit index or instruction index */
} rv_fixup;

/* A fixed assignment holds across every edge, including the back edge.
 * Only the low word is mapped. High halves always use their frame address. */
enum { RV_LOOP_REGS = 7, RV_LOOP_STACK = 4 };
typedef struct rv_pins {
    unsigned stack_count, count;
    nj_u1 local[RV_LOOP_REGS];
    unsigned local_end;
} rv_pins;

static const nj_u1 rv_pin_reg[RV_LOOP_REGS] = {5, 6, 16, 17, 31, RV_T4, RV_T5};

/* Value identities only need to survive along a straight-line path. Zero
 * denotes an untracked value. Pinned loops check frame-base overlap before
 * entering, so a local write does not change any operand-stack identity. */
typedef struct rv_values {
    nj_u2 locals[2048 / RV_SLOT_BYTES];
    nj_u2 stack[2 * NJ_JIT_MAX_BLOCK_INSNS];
    nj_u2 next, nonnull, array, index;
    unsigned lo, hi;
    const nj_field *static_field;
    nj_u2 static_value;
} rv_values;

typedef struct rv_writer {
    rv_pins pins;
    rv_values values;
    nj_u1 *buf;
    nj_size used;
    nj_size capacity;
    int failed;
    unsigned nfixups;
    rv_fixup fixups[RV_MAX_FIXUPS];
    int counter;      /* track completed bytecodes in a3 */
    unsigned pending; /* linear bytecodes not yet added to a3 */
    int loop;         /* emit the budget check at the loop head */
#if NJ_JIT_RV32_REG_CACHE
    rv_cached regs[2];
#endif
} rv_writer;

typedef struct rv_bytecode {
    unsigned op;
    unsigned local;
    int immediate;
    int need;
    int change;
    nj_u4 length;
    const nj_field *field;   /* field opcodes only */
    int guarding;            /* instruction can fault at run time */
    int static_guard;        /* getstatic/putstatic: class may be unready */
    int branch;              /* 0 none, 1 conditional, 2 unconditional */
    nj_u4 target;            /* absolute branch target pc */
} rv_bytecode;

#if NJ_JIT_RV32_REG_CACHE
static rv_cached *rv_reg(rv_writer *w, unsigned reg)
{
    return reg == RV_T0 ? &w->regs[0] :
           (reg == RV_T1 ? &w->regs[1] : NULL);
}

static int rv_constant(rv_writer *w, unsigned reg, nj_u4 *value)
{
    rv_cached *c = rv_reg(w, reg);
    if (reg == RV_ZERO) {
        *value = 0u;
        return 1;
    }
    if (!c || !c->known) return 0;
    *value = c->value;
    return 1;
}

static void rv_result(rv_writer *w, unsigned reg, int known, nj_u4 value)
{
    rv_cached *c = rv_reg(w, reg);
    if (!c) return;
    c->memory = 0;
    c->known = known;
    c->value = value;
}

static int rv_at(rv_writer *w, unsigned reg, unsigned base, int offset)
{
    rv_cached *c = rv_reg(w, reg);
    return c && c->memory && c->base == base && c->offset == offset;
}

/* A dynamic write may alias either ABI base. */
static void rv_forget_memory(rv_writer *w)
{
    unsigned i;
    for (i = 0u; i < 2u; i++) w->regs[i].memory = 0;
}

static nj_u4 rv_sar(nj_u4 value, unsigned shift)
{
    shift &= 31u;
    if (shift == 0u) return value;
    return (value >> shift) |
           ((value & 0x80000000u) ? (0xffffffffu << (32u - shift)) : 0u);
}

static int rv_binary_constant(unsigned funct7, unsigned funct3,
                              nj_u4 a, nj_u4 b, nj_u4 *value)
{
    if (funct7 == 1u) {
        if (funct3 != 0u) return 0; /* Never fold DIV/REM. */
        *value = a * b;
    } else if (funct7 == 0x20u) {
        if (funct3 == 0u) *value = a - b;
        else if (funct3 == 5u) *value = rv_sar(a, b);
        else return 0;
    } else if (funct7 == 0u) {
        switch (funct3) {
        case 0u: *value = a + b; break;
        case 1u: *value = a << (b & 31u); break;
        case 4u: *value = a ^ b; break;
        case 5u: *value = a >> (b & 31u); break;
        case 6u: *value = a | b; break;
        case 7u: *value = a & b; break;
        default: return 0;
        }
    } else return 0;
    return 1;
}

static void rv_record_i(rv_writer *w, unsigned funct3,
                        unsigned rd, unsigned rs1, int immediate)
{
    nj_u4 value = 0u;
    int known = rv_constant(w, rs1, &value);
    if (known) {
        if (funct3 == 0u) value += (nj_u4)immediate;
        else if (funct3 == 1u) value <<= (unsigned)immediate & 31u;
        else if (funct3 == 5u) {
            if ((immediate & 0x400) != 0)
                value = rv_sar(value, (unsigned)immediate);
            else value >>= (unsigned)immediate & 31u;
        } else known = 0;
    }
    rv_result(w, rd, known, value);
}

static void rv_record_store(rv_writer *w, unsigned opcode, unsigned funct3,
                            unsigned rs, unsigned base, int offset)
{
    unsigned i;
    int width = opcode == 0x27u && funct3 == 3u ? 8 : 4;
    for (i = 0u; i < 2u; i++) {
        rv_cached *c = &w->regs[i];
        /* Distinct ABI bases may alias. Within one base, invalidate every
         * intersecting word, including both halves of a floating double. */
        if (c->memory && (c->base != base ||
            (c->offset < offset + width && offset < c->offset + 4)))
            c->memory = 0;
    }
    if (opcode == 0x23u) {
        rv_cached *c = rv_reg(w, rs);
        if (c) {
            c->base = base;
            c->offset = offset;
            c->memory = 1;
        }
    }
}
#endif

#if !NJ_JIT_RV32_REG_CACHE
static void rv_forget_memory(rv_writer *w)
{
    (void)w;
}
#endif

/* A control-flow join can arrive with different constants as well as different
 * slot contents. The linear emitter's preceding path proves neither there. */
static void rv_forget_values(rv_writer *w)
{
    rv_forget_memory(w);
#if NJ_JIT_RV32_REG_CACHE
    w->regs[0].known = w->regs[1].known = 0;
#endif
}

static int rv_imm12(int value)
{
    return value >= -2048 && value <= 2047;
}

static void rv_li(rv_writer *w, unsigned rd, nj_s4 value);

static void rv_u32(rv_writer *w, nj_u4 word)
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

#if NJ_JIT_RV32_C
static void rv_u16(rv_writer *w, nj_u2 word)
{
    if (w->failed) return;
    if (w->used > w->capacity || w->capacity - w->used < 2u) {
        w->failed = 1;
        return;
    }
    w->buf[w->used++] = (nj_u1)word;
    w->buf[w->used++] = (nj_u1)(word >> 8);
}
#endif

static void rv_r(rv_writer *w, unsigned opcode, unsigned funct7,
                 unsigned funct3, unsigned rd, unsigned rs1, unsigned rs2)
{
#if NJ_JIT_RV32_REG_CACHE
    nj_u4 a, b, value = 0u, previous;
    int known = opcode == 0x33u && rv_constant(w, rs1, &a) &&
                rv_constant(w, rs2, &b) &&
                rv_binary_constant(funct7, funct3, a, b, &value);
    if (known && (rv_imm12((nj_s4)value) ||
        (rv_constant(w, rd, &previous) && previous == value))) {
        /* At most one immediate instruction, or no instruction if unchanged.
         * Keep the following store even when the arithmetic folds away. */
        rv_li(w, rd, (nj_s4)value);
        return;
    }
#endif
    rv_u32(w, ((nj_u4)funct7 << 25) | ((nj_u4)rs2 << 20) |
           ((nj_u4)rs1 << 15) | ((nj_u4)funct3 << 12) |
           ((nj_u4)rd << 7) | (nj_u4)opcode);
#if NJ_JIT_RV32_REG_CACHE
    if (opcode == 0x33u) rv_result(w, rd, known, value);
#endif
}

#if NJ_JIT_RV32_C
/* C.LW and C.SW share uimm[5:3|2|6]. Leave negative stack offsets,
 * unaligned fields, FP accesses and larger locals to the full encoder. */
static int rv_compact_word(rv_writer *w, unsigned store, unsigned reg,
                           unsigned base, int offset)
{
    unsigned u = (unsigned)offset;
    if (reg - 8u >= 8u || base - 8u >= 8u || u > 124u || (u & 3u)) return 0;
    rv_u16(w, (nj_u2)((store ? 0xc000u : 0x4000u) | ((u & 56u) << 7) |
                      ((base - 8u) << 7) | ((u & 4u) << 4) |
                      ((u & 64u) >> 1) | ((reg - 8u) << 2)));
    return 1;
}
#endif

static void rv_i(rv_writer *w, unsigned opcode, unsigned funct3,
                 unsigned rd, unsigned rs1, int immediate)
{
    if (!rv_imm12(immediate)) {
        w->failed = 1;
        return;
    }
#if NJ_JIT_RV32_C
    if (!(opcode == 0x03u && funct3 == 2u &&
          rv_compact_word(w, 0u, rd, rs1, immediate)))
#endif
    rv_u32(w, (((nj_u4)immediate & 0xfffu) << 20) |
           ((nj_u4)rs1 << 15) | ((nj_u4)funct3 << 12) |
           ((nj_u4)rd << 7) | (nj_u4)opcode);
#if NJ_JIT_RV32_REG_CACHE
    if (opcode == 0x13u) rv_record_i(w, funct3, rd, rs1, immediate);
    else if (opcode == 0x03u) rv_result(w, rd, 0, 0u);
#endif
}

static void rv_addi(rv_writer *w, unsigned rd, unsigned rs1, int immediate)
{
#if NJ_JIT_RV32_C
    if (rd != RV_ZERO && immediate >= -32 && immediate <= 31) {
        nj_u2 imm = (nj_u2)((nj_u4)immediate & 0x3fu);
        if (rs1 == RV_ZERO) { /* c.li rd, imm */
            rv_u16(w, (nj_u2)(0x4001u | (rd << 7) |
                              ((imm & 0x20u) << 7) | ((imm & 31u) << 2)));
#if NJ_JIT_RV32_REG_CACHE
            rv_record_i(w, 0u, rd, rs1, immediate);
#endif
            return;
        }
        if (rd == rs1 && immediate != 0) { /* c.addi rd, nzimm */
            rv_u16(w, (nj_u2)(0x0001u | (rd << 7) |
                              ((imm & 0x20u) << 7) | ((imm & 31u) << 2)));
#if NJ_JIT_RV32_REG_CACHE
            rv_record_i(w, 0u, rd, rs1, immediate);
#endif
            return;
        }
    }
#endif
    rv_i(w, 0x13u, 0u, rd, rs1, immediate);
}

/* Count a straight-line run once. Every control-flow edge and fault guard
 * flushes first, so a3 still describes exactly the path actually executed. */
static void rv_flush_count(rv_writer *w)
{
    if (w->counter && w->pending != 0u) {
        rv_addi(w, RV_A3, RV_A3, (int)w->pending);
        w->pending = 0u;
    }
}

static void rv_li(rv_writer *w, unsigned rd, nj_s4 value)
{
    int low;
    nj_u4 high;
#if NJ_JIT_RV32_REG_CACHE
    nj_u4 previous;
    if (rv_constant(w, rd, &previous) && previous == (nj_u4)value) return;
#endif
    if (rv_imm12(value)) {
        rv_addi(w, rd, RV_ZERO, value);
        return;
    }
    /* Unsigned addition also handles 0x7fffffff and 0xffffffff safely. */
    high = ((nj_u4)value + 0x800u) & 0xfffff000u;
    low = (int)((nj_u4)value & 0xfffu);
    if (low >= 2048) low -= 4096;
    rv_u32(w, high | ((nj_u4)rd << 7) | 0x37u); /* lui */
#if NJ_JIT_RV32_REG_CACHE
    rv_result(w, rd, 1, high);
#endif
    if (low != 0) rv_addi(w, rd, rd, low);
}

static unsigned rv_pinned(const rv_writer *w, unsigned base, int offset)
{
    const rv_pins *p = &w->pins;
    unsigned i, slot;
    if (!p->count || offset < 0 || offset % RV_SLOT_BYTES) return 0u;
    slot = (unsigned)offset / RV_SLOT_BYTES;
    if (base == RV_SP_ARG)
        return slot < p->stack_count ? rv_pin_reg[slot] : 0u;
    if (base == RV_LOCALS_ARG)
        for (i = p->stack_count; i < p->count; ++i)
            if (p->local[i] == slot) return rv_pin_reg[i];
    return 0u;
}

static void rv_move(rv_writer *w, unsigned rd, unsigned src)
{
    if (rd == src) return;
#if NJ_JIT_RV32_C
    if (src && rd) {
        rv_u16(w, (nj_u2)(0x8002u | (rd << 7) | (src << 2))); /* c.mv */
#if NJ_JIT_RV32_REG_CACHE
        rv_record_i(w, 0u, rd, src, 0);
#endif
        return;
    }
#endif
    rv_addi(w, rd, src, 0);
}

static void rv_load(rv_writer *w, unsigned rd, unsigned base, int offset)
{
    unsigned pin = rv_pinned(w, base, offset);
    if (pin) {
        rv_move(w, rd, pin);
        return;
    }
#if NJ_JIT_RV32_REG_CACHE
    unsigned other = rd == RV_T0 ? RV_T1 : RV_T0;
    rv_cached *c;
    if (rv_at(w, rd, base, offset)) return;
    if (rv_at(w, other, base, offset))
        rv_addi(w, rd, other, 0); /* copy the already-loaded word */
    else
#endif
        rv_i(w, 0x03u, 2u, rd, base, offset); /* lw */
#if NJ_JIT_RV32_REG_CACHE
    c = rv_reg(w, rd);
    if (c) {
        c->base = base;
        c->offset = offset;
        c->memory = 1;
    }
#endif
}

static void rv_store_op(rv_writer *w, unsigned opcode, unsigned funct3,
                        unsigned rs, unsigned base, int offset)
{
    nj_u4 imm;
    if (!rv_imm12(offset)) {
        w->failed = 1;
        return;
    }
    imm = (nj_u4)offset & 0xfffu;
#if NJ_JIT_RV32_C
    if (!(opcode == 0x23u && funct3 == 2u &&
          rv_compact_word(w, 1u, rs, base, offset)))
#endif
    rv_u32(w, ((imm >> 5) << 25) | ((nj_u4)rs << 20) |
           ((nj_u4)base << 15) | ((nj_u4)funct3 << 12) |
           ((imm & 31u) << 7) | (nj_u4)opcode);
#if NJ_JIT_RV32_REG_CACHE
    if (base == RV_SP_ARG || base == RV_LOCALS_ARG) {
        rv_record_store(w, opcode, funct3, rs, base, offset);
    } else {
        rv_forget_memory(w); /* unknown alias through a dynamic object base */
    }
#endif
}

static void rv_store(rv_writer *w, unsigned rs, unsigned base, int offset)
{
    unsigned pin = rv_pinned(w, base, offset);
    if (pin) rv_move(w, pin, rs);
    else rv_store_op(w, 0x23u, 2u, rs, base, offset); /* sw */
}

/* Select a pinned word directly as an instruction input. A scratch copy
 * would add a move to every load/operate/store pair inside the loop. */
static unsigned rv_input(rv_writer *w, unsigned scratch, unsigned base, int offset)
{
    unsigned pin = rv_pinned(w, base, offset);
    if (pin) return pin;
    rv_load(w, scratch, base, offset);
    return scratch;
}

static void rv_transfer(rv_writer *w, unsigned scratch, unsigned dst, int to,
                        unsigned src, int from)
{
    unsigned pin = rv_pinned(w, dst, to);
    if (pin) rv_load(w, pin, src, from);
    else rv_store(w, rv_input(w, scratch, src, from), dst, to);
}

/* Zero-extended/sign-extended loads used for field and array payloads. The
 * base is a dynamic object pointer, never a cached ABI base. */
static void rv_load_mem(rv_writer *w, unsigned rd, unsigned funct3,
                        unsigned base, int offset)
{
    rv_i(w, 0x03u, funct3, rd, base, offset);
}

static void rv_store_mem(rv_writer *w, unsigned funct3, unsigned rs,
                         unsigned base, int offset)
{
    rv_store_op(w, 0x23u, funct3, rs, base, offset);
}

static void rv_copy_slot(rv_writer *w, unsigned dst, int dst_offset,
                         unsigned src, int src_offset)
{
    rv_load(w, RV_T0, src, src_offset);
    rv_load(w, RV_T1, src, src_offset + 4);
    rv_store(w, RV_T0, dst, dst_offset);
    rv_store(w, RV_T1, dst, dst_offset + 4);
}

/* ---- branches and fault exits ---------------------------------------- */

static void rv_branch(rv_writer *w, unsigned funct3, unsigned rs1,
                      unsigned rs2, unsigned kind, unsigned target)
{
    nj_u4 word = ((nj_u4)rs2 << 20) | ((nj_u4)rs1 << 15) |
                 ((nj_u4)funct3 << 12) | 0x63u;
    if (w->failed) return;
    if (w->nfixups >= RV_MAX_FIXUPS) {
        w->failed = 1;
        return;
    }
    if (w->used > w->capacity || w->capacity - w->used < 4u) {
        w->failed = 1;
        return;
    }
    w->fixups[w->nfixups].at = w->used;
    w->fixups[w->nfixups].word = word;
    w->fixups[w->nfixups].kind = (nj_u1)kind;
    w->fixups[w->nfixups].target = (nj_u2)target;
    w->nfixups++;
    rv_u32(w, word);
}

static void rv_guard_zero(rv_writer *w, unsigned rs, unsigned fault)
{
    rv_flush_count(w);
    rv_branch(w, 0u, rs, RV_ZERO, RV_FIX_FAULT, fault);  /* beq rs, zero */
}

static void rv_guard_nonzero(rv_writer *w, unsigned rs, unsigned fault)
{
    rv_flush_count(w);
    rv_branch(w, 1u, rs, RV_ZERO, RV_FIX_FAULT, fault);  /* bne rs, zero */
}

static void rv_guard_geu(rv_writer *w, unsigned rs1, unsigned rs2,
                         unsigned fault)
{
    rv_flush_count(w);
    rv_branch(w, 7u, rs1, rs2, RV_FIX_FAULT, fault);     /* bgeu rs1, rs2 */
}

static void rv_ret(rv_writer *w)
{
#if NJ_JIT_RV32_C
    rv_u16(w, 0x8082u); /* c.jr ra */
#else
    rv_i(w, 0x67u, 0u, RV_ZERO, RV_RA, 0); /* jalr zero, ra, 0 */
#endif
}

static void rv_patch_branch(nj_u1 *buf, const rv_fixup *f, nj_size target)
{
    nj_u4 word = f->word;
    nj_u4 imm = (nj_u4)(target - f->at);
    word |= ((imm >> 12) & 1u) << 31;
    word |= ((imm >> 5) & 0x3fu) << 25;
    word |= ((imm >> 1) & 0xfu) << 8;
    word |= ((imm >> 11) & 1u) << 7;
    buf[f->at] = (nj_u1)word;
    buf[f->at + 1u] = (nj_u1)(word >> 8);
    buf[f->at + 2u] = (nj_u1)(word >> 16);
    buf[f->at + 3u] = (nj_u1)(word >> 24);
}

/* Branch over a short normalisation sequence inside one instruction.  The
 * target is a byte offset already known here, so the fixup is patched at once
 * and the block-level fixup pass ignores it. */
static unsigned rv_emit_skip_nonzero(rv_writer *w, unsigned rs)
{
    unsigned index = w->nfixups;
    rv_branch(w, 1u, rs, RV_ZERO, RV_FIX_SKIP, 0u); /* bne rs, zero */
    return index;
}

static nj_u4 rv_fault_word(unsigned index, nj_u4 completed)
{
    return NJ_JIT_FAULT_BIT |
           ((nj_u4)(index & NJ_JIT_FAULT_INDEX_MASK) <<
            NJ_JIT_FAULT_INDEX_SHIFT) |
           (completed & NJ_JIT_FAULT_COMPLETED_MASK);
}

/* ---- decoding -------------------------------------------------------- */

static int rv_s8(unsigned value)
{
    return value < 128u ? (int)value : (int)value - 256;
}

static int rv_s16(unsigned value)
{
    return value < 32768u ? (int)value : (int)value - 65536;
}

static const nj_field *rv_field_operand(nj_vm *vm, const nj_method *m,
                                        nj_u4 index)
{
    const nj_field *f;
    nj_u4 last;
    if (!vm) return NULL;
    f = nj_jit_instance_field(vm, m->owner, index);
    if (!f) return NULL;
    /* A direct imm12 displacement must hold the whole payload. */
    if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) last = 1u;
    else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) last = 2u;
    else last = (nj_u4)(f->width == 2u ? 8u : 4u);
    if ((nj_u4)f->offset + last > 2047u) return NULL;
    return f;
}

/* Static fields need no displacement check: the emitter materialises the slot
 * address itself, so only the class-initialisation state matters. */
static int rv_static_operand(nj_vm *vm, const nj_method *m, nj_u4 index,
                             rv_bytecode *b)
{
    const nj_field *f = nj_jit_static_field(vm, m->owner, index);
    if (!f) return 0;
    b->field = f;
    /* READY is terminal, so a class that is already initialised needs no
     * run-time check; otherwise the block faults back to the interpreter. */
    b->static_guard = f->owner && f->owner->state != NJ_CLASS_READY;
    return 1;
}

static int rv_decode(nj_vm *vm, const nj_method *m, nj_u4 pc, rv_bytecode *b)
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
    b->branch = 0;
    b->target = pc;

    if (op == 0xc4u) { /* wide: no partial operand reads */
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
        /* This first backend deliberately stops before large local offsets. */
        if (b->local * RV_SLOT_BYTES + (slots == 2 ? 8u : 0u) > 2047u)
            return 0;
        b->need = op >= 0x36u ? slots : 0;
        b->change = op >= 0x36u ? -slots : slots;
        return 1;
    }

    switch (op) {
    case 0x00: return 1; /* nop */
    case 0x01: /* aconst_null: RV32 references are 32 bits */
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
        b->immediate = rv_s8(code[1]);
        b->change = 1;
        return 1;
    case 0x11:
        if (left < 3u) return 0;
        b->length = 3u;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        b->change = 1;
        return 1;
    case 0x12: case 0x13: { /* numeric ldc/ldc_w, no resolution */
        nj_u4 bits;
        unsigned index;
        b->length = op == 0x12u ? 2u : 3u;
        if (left < b->length) return 0;
        index = op == 0x12u ? code[1] :
                ((unsigned)code[1] << 8) | code[2];
        if (!nj_jit_numeric_constant(m, index, &bits)) return 0;
        b->immediate = (nj_s4)bits;
        b->change = 1;
        return 1;
    }
    case 0x2e: /* iaload */
        if (!vm) return 0; /* array operands cannot be checked without a VM */
        b->need = 2;
        b->change = -1;
        b->guarding = 1;
        return 1;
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
#if NJ_ENABLE_LONG
    case 0x85: /* i2l */
        b->need = 1;
        b->change = 1;
        return 1;
    case 0x88: /* l2i */
        b->need = 2;
        b->change = -1;
        return 1;
    case 0x79: case 0x7b: case 0x7d: /* lshl, lshr, lushr */
        b->need = 3;
        b->change = -1;
        return 1;
#if NJ_JIT_RV32_M
    case 0x69: /* lmul */
#endif
    case 0x61: case 0x65:                       /* ladd, lsub */
    case 0x7f: case 0x81: case 0x83:            /* land, lor, lxor */
    case 0x94:                                  /* lcmp */
        b->need = 4;
        b->change = op == 0x94u ? -3 : -2;
        return 1;
#endif
    case 0x60: case 0x64: /* iadd/isub */
    case 0x78: case 0x7a: case 0x7c: /* ishl/ishr/iushr */
    case 0x7e: case 0x80: case 0x82: /* iand/ior/ixor */
        b->need = 2;
        b->change = -1;
        return 1;
#if NJ_JIT_RV32_M
    case 0x68: case 0x6c: case 0x70: /* imul/idiv/irem */
        b->need = 2;
        b->change = -1;
        if (op != 0x68u) b->guarding = 1; /* zero divisor faults */
        return 1;
#endif
    case 0x74: case 0x91: case 0x92: case 0x93: /* ineg/i2b/i2c/i2s */
        b->need = 1;
        return 1;
    case 0x84: /* iinc, including signed 16-bit wide immediates */
        if (b->local >= m->max_locals ||
            b->local * RV_SLOT_BYTES > 2047u) return 0;
        b->length = wide ? 6u : 3u;
        if (left < b->length) return 0;
        b->immediate = wide ? rv_s16(((unsigned)code[4] << 8) | code[5]) :
                              rv_s8(code[2]);
        return 1;
    case 0xb4: /* getfield */
    case 0xb5: { /* putfield */
        unsigned index;
        int is_put = op == 0xb5u;
        if (left < 3u) return 0;
        b->length = 3u;
        index = ((unsigned)code[1] << 8) | code[2];
        b->field = rv_field_operand(vm, m, index);
        if (!b->field) return 0;
        if (is_put) {
            b->need = 1 + (int)b->field->width;
            b->change = -b->need;
        } else {
            b->need = 1;
            b->change = b->field->width == 2u ? 1 : 0;
        }
        b->guarding = 1; /* null receiver */
        return 1;
    }
    case 0xb2: case 0xb3: { /* getstatic / putstatic */
        unsigned index;
        int is_put = op == 0xb3u;
        if (left < 3u) return 0;
        b->length = 3u;
        index = ((unsigned)code[1] << 8) | code[2];
        if (!rv_static_operand(vm, m, index, b)) return 0;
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
    case 0x9d: case 0x9e: /* if<cond>: pop 1, signed compare against zero */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 1;
        b->change = -1;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0x9f: case 0xa0: case 0xa1: case 0xa2:
    case 0xa3: case 0xa4: /* if_icmp<cond>: pop 2 */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 2;
        b->change = -2;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0xa5: case 0xa6: /* if_acmpeq/ne: RV32 references are 32 bits */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 2;
        b->change = -2;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0xa7: /* goto */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->branch = 2;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
    case 0xc6: case 0xc7: /* ifnull / ifnonnull */
        b->length = 3u;
        if (left < 3u) return 0;
        b->immediate = rv_s16(((unsigned)code[1] << 8) | code[2]);
        if (pc + (nj_u4)b->immediate >= m->code_len) return 0;
        b->need = 1;
        b->change = -1;
        b->branch = 1;
        b->target = pc + (nj_u4)b->immediate;
        return 1;
#if NJ_ENABLE_FLOAT && NJ_JIT_RV32_F
    case 0x62: case 0x66: case 0x6a: case 0x6e: /* float binary */
        b->need = 2;
        b->change = -1;
        return 1;
    case 0x76: /* fneg */
        b->need = 1;
        return 1;
#if NJ_ENABLE_LONG && NJ_JIT_RV32_D
    case 0x63: case 0x67: case 0x6b: case 0x6f: /* double binary */
        b->need = 4;
        b->change = -2;
        return 1;
    case 0x77: /* dneg */
        b->need = 2;
        return 1;
#endif
#endif
    default:
        return 0;
    }
}

/* ---- emission -------------------------------------------------------- */

static void rv_reset_values(rv_writer *w)
{
    if (w->pins.count) memset(&w->values, 0, sizeof(w->values));
}

static nj_u2 rv_stack_value(const rv_writer *w, int slot)
{
    if (!w->pins.count || slot < 0 ||
        (unsigned)slot >= 2u * NJ_JIT_MAX_BLOCK_INSNS) return 0;
    return w->values.stack[slot];
}

/* Track low-word copies to local and operand slots. Most operations produce
 * a fresh identity. A dynamic write could alias the frame in a direct native
 * invocation, so start over after it. No proof is carried across a join. */
static void rv_track_values(rv_writer *w, const rv_bytecode *b, int depth)
{
    rv_values *v = &w->values;
    unsigned op = b->op;
    int at = depth - b->need, end = depth + b->change;
    if (!w->pins.count) return;
    if (op == 0xb3u || op == 0xb5u || op == 0x4fu ||
        (op >= 0x54u && op <= 0x56u)) {
        rv_reset_values(w);
        return;
    }
    if (op >= 0x36u && op <= 0x3au) {
        v->locals[b->local] = rv_stack_value(w, at);
        if (b->need == 2) v->locals[b->local + 1u] = 0;
    } else if (op == 0x84u) {
        v->locals[b->local] = 0;
    } else if (op >= 0x15u && op <= 0x19u && b->change == 1) {
        nj_u2 *value = &v->locals[b->local];
        if (!*value) *value = ++v->next;
        v->stack[depth] = *value;
        return;
    } else if (op == 0x59u) {
        v->stack[depth] = rv_stack_value(w, at);
        return;
    } else if (op == 0xb2u && b->change == 1) {
        if (v->static_field != b->field) {
            v->static_field = b->field;
            v->static_value = ++v->next;
        }
        v->stack[depth] = v->static_value;
        return;
    }
    for (; at < end; ++at) v->stack[at] = ++v->next;
}

static void rv_guard_receiver(rv_writer *w, unsigned reg, int slot,
                              unsigned fault)
{
    nj_u2 value = rv_stack_value(w, slot / RV_SLOT_BYTES);
    if (value && (value == w->values.nonnull || value == w->values.array)) return;
    rv_guard_zero(w, reg, fault);
    w->values.nonnull = value;
}

/* Guard before replacing a pinned receiver. Wide fields need the original
 * base for a second load, so keep it in scratch until both halves are read. */
static void rv_field_load(rv_writer *w, const nj_field *f, int top,
                          unsigned fault)
{
    int slot = top - RV_SLOT_BYTES;
    unsigned base = RV_T0, rd = RV_T1, f3 = 2u;
    if (f->width == 2u) rv_load(w, base, RV_SP_ARG, slot);
    else {
        base = rv_input(w, RV_T0, RV_SP_ARG, slot);
        if (base != RV_T0) rd = base;
    }
    rv_guard_receiver(w, base, slot, fault);
    if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) f3 = 0u;
    else if (f->ptype == NJ_PT_CHAR) f3 = 5u;
    else if (f->ptype == NJ_PT_SHORT) f3 = 1u;
    rv_load_mem(w, rd, f3, base, (int)f->offset);
    if (rd == RV_T1) rv_store(w, rd, RV_SP_ARG, slot);
    if (f->width == 2u) {
        rv_load_mem(w, RV_T1, 2u, base, (int)f->offset + 4);
        rv_store(w, RV_T1, RV_SP_ARG, top - 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, top);
    }
}

static int rv_absolute_base(rv_writer *w, const void *pointer, int tail)
{
    nj_u4 address = (nj_u4)(uintptr_t)pointer;
    int low = (int)(address & 0xfffu);
    if (low >= 2048) low -= 4096;
    if (!rv_imm12(low + tail)) low = 0;
    /* Fold the signed low bits into the following load or store. */
    rv_li(w, RV_T0, (nj_s4)(address - (nj_u4)low));
    return low;
}

/* The interpreter runs <clinit> on the first static access, which the JIT
 * cannot do; a class that was not READY when this block was built gets a
 * run-time state check that faults back to the interpreter, which initialises
 * it and re-executes the bytecode.  A READY class never goes back, so blocks
 * built after initialisation check nothing. */
static void rv_static_prepare(rv_writer *w, const rv_bytecode *b,
                              unsigned fault)
{
    int offset;
    if (!b->static_guard || !b->field || !b->field->owner) return;
    offset = rv_absolute_base(w, &b->field->owner->state, 0);
    rv_load_mem(w, RV_T1, 0u, RV_T0, offset);
    rv_addi(w, RV_T1, RV_T1, -(int)NJ_CLASS_READY);
    rv_guard_nonzero(w, RV_T1, fault);
}

/* Static slots live in vm->statics, which the block ABI does not pass in.  The
 * array is allocated once per VM and the code cache dies with that VM, so the
 * absolute address of the slot is a compile-time constant here. */
static int rv_static_addr(rv_writer *w, nj_vm *vm, const nj_field *f)
{
    return rv_absolute_base(w, &vm->statics[f->offset], f->width == 2u ? 4 : 0);
}

/* Null, array-kind, length and element-kind guards shared by every array
 * opcode, then the element address.  RV_T0 ends up holding that address and
 * RV_T1/RV_T2 are scratch.  Guard order matches the interpreter: a null
 * reference raises NPE before the index is even considered, and the element
 * kind covers booleans and bytes with one range check. */
static void rv_array_addr(rv_writer *w, int array_slot, int index_slot,
                          unsigned shift, unsigned lo, unsigned hi,
                          int boolean_result, unsigned fault)
{
    rv_values *v = &w->values;
    nj_u2 array = rv_stack_value(w, array_slot / RV_SLOT_BYTES);
    nj_u2 subscript = rv_stack_value(w, index_slot / RV_SLOT_BYTES);
    int same_array = array && array == v->array;
    int same_type = same_array && lo == v->lo && hi == v->hi;
    unsigned base = rv_input(w, RV_T0, RV_SP_ARG, array_slot);
    unsigned index;
    rv_guard_receiver(w, base, array_slot, fault);
    index = rv_input(w, RV_T1, RV_SP_ARG, index_slot);
    if (!same_array) {
        rv_load_mem(w, RV_T2, 0u, base, RV_OBJ_KIND);   /* lb kind */
        rv_addi(w, RV_T2, RV_T2, -(int)NJ_OBJ_ARRAY);
        rv_guard_nonzero(w, RV_T2, fault);
    }
    if (!same_array || !subscript || subscript != v->index) {
        rv_load_mem(w, RV_T2, 2u, base, RV_OBJ_LENGTH);
        rv_guard_geu(w, index, RV_T2, fault);
    }
    if (!same_type || boolean_result) {
        rv_load_mem(w, RV_T2, 5u, base, RV_OBJ_AFLAGS);
        rv_addi(w, RV_T2, RV_T2, -(int)lo);
        if (!same_type) {
            if (lo == hi) rv_guard_nonzero(w, RV_T2, fault);
            else {
                rv_li(w, RV_T3, (nj_s4)(hi - lo + 1u));
                rv_guard_geu(w, RV_T2, RV_T3, fault);
            }
        }
    }
    v->array = array;
    v->index = subscript;
    v->lo = lo;
    v->hi = hi;
    rv_load_mem(w, RV_T0, 2u, base, RV_OBJ_DATA);
    if (shift != 0u) {
        rv_i(w, 0x13u, 1u, RV_T1, index, (int)shift);
        index = RV_T1; /* preserve the Java index, even in a popped slot */
    }
    rv_r(w, 0x33u, 0u, 0u, RV_T0, RV_T0, index);
}

#if NJ_ENABLE_LONG
/* T2 receives the word with bits carried in from T1. Java masks the
 * distance to six bits, RV32 shifts use the low five. */
static void rv_long_shift(rv_writer *w, unsigned op, int dst)
{
    int left = op == 0x79u, sign = op == 0x7bu;
    unsigned shift = left ? 1u : 5u, reverse = left ? 5u : 1u;
    int outer = left ? dst + 4 : dst, inner = left ? dst : dst + 4;
    unsigned skip;
#if NJ_JIT_RV32_REG_CACHE
    nj_u4 n;
#endif
    rv_load(w, RV_T0, RV_SP_ARG, dst + 2 * RV_SLOT_BYTES);
    rv_load(w, RV_T2, RV_SP_ARG, outer);
    rv_load(w, RV_T1, RV_SP_ARG, inner);
#if NJ_JIT_RV32_REG_CACHE
    if (rv_constant(w, RV_T0, &n) && (n & 63u) > 0u && (n & 63u) < 32u) {
        int bits = (int)(n & 31u);
        rv_i(w, 0x13u, shift, RV_T2, RV_T2, bits);
        rv_i(w, 0x13u, reverse, RV_T3, RV_T1, 32 - bits);
        rv_i(w, 0x13u, shift, RV_T1, RV_T1, (sign ? 0x400 : 0) | bits);
    } else
#endif
    {
        rv_i(w, 0x13u, 7u, RV_T3, RV_T0, 32); /* andi */
        skip = w->nfixups;
        rv_branch(w, 0u, RV_T3, RV_ZERO, RV_FIX_SKIP, 0u);
        rv_move(w, RV_T2, RV_T1);
        if (sign) rv_i(w, 0x13u, 5u, RV_T1, RV_T1, 0x41f);
        else rv_move(w, RV_T1, RV_ZERO);
        if (!w->failed) rv_patch_branch(w->buf, &w->fixups[skip], w->used);
        rv_forget_values(w);
        /* Split the opposite shift into 1 + (31 - n). This also
         * produces zero carry for distances 0 and 32. */
        rv_r(w, 0x33u, 0u, shift, RV_T2, RV_T2, RV_T0);
        rv_i(w, 0x13u, reverse, RV_T3, RV_T1, 1);
        rv_r(w, 0x33u, sign ? 0x20u : 0u, shift, RV_T1, RV_T1, RV_T0);
        rv_i(w, 0x13u, 4u, RV_T0, RV_T0, -1);
        rv_r(w, 0x33u, 0u, reverse, RV_T3, RV_T3, RV_T0);
    }
    rv_r(w, 0x33u, 0u, 6u, RV_T2, RV_T2, RV_T3);
    rv_store(w, RV_T2, RV_SP_ARG, outer);
    rv_store(w, RV_T1, RV_SP_ARG, inner);
    rv_store(w, RV_ZERO, RV_SP_ARG, dst + RV_SLOT_BYTES);
}
#endif

static void rv_emit(nj_vm *vm, rv_writer *w, const rv_bytecode *b, int delta,
                    unsigned fault)
{
    unsigned op = b->op;
    int top = delta * RV_SLOT_BYTES;
    int local = (int)b->local * RV_SLOT_BYTES;
    unsigned funct3 = 0u, funct7 = 0u;
    unsigned push = RV_T0, lhs = RV_T0, rhs = RV_T1;
#if NJ_JIT_RV32_REG_CACHE
    /* Preserve the preceding operand instead of always overwriting t0. */
    if (rv_at(w, RV_T0, RV_SP_ARG, top - RV_SLOT_BYTES)) push = RV_T1;
#endif
    if (op >= 0x15u && op <= 0x19u) {
        if (b->change == 2) {
            rv_copy_slot(w, RV_SP_ARG, top, RV_LOCALS_ARG, local);
            rv_store(w, RV_ZERO, RV_SP_ARG, top + RV_SLOT_BYTES);
        } else {
            rv_transfer(w, push, RV_SP_ARG, top, RV_LOCALS_ARG, local);
        }
        return;
    }
    if (op >= 0x36u && op <= 0x3au) {
        if (b->need == 2) {
            rv_copy_slot(w, RV_LOCALS_ARG, local, RV_SP_ARG, top - 16);
            rv_store(w, RV_ZERO, RV_LOCALS_ARG, local + RV_SLOT_BYTES);
        } else {
            /* nj_value.bits is nj_u4, so istore/fstore copy only 32 bits,
             * just like reference stores on RV32. Leave the upper half alone. */
            rv_transfer(w, RV_T0, RV_LOCALS_ARG, local,
                        RV_SP_ARG, top - RV_SLOT_BYTES);
        }
        return;
    }
    switch (op) {
    case 0x00: case 0x57: case 0x58:
        return; /* Only the C caller updates the Java sp/pc. */
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05:
    case 0x06: case 0x07: case 0x08: case 0x0b: case 0x0c: case 0x0d:
    case 0x10: case 0x11: case 0x12: case 0x13:
        lhs = rv_pinned(w, RV_SP_ARG, top);
        rv_li(w, lhs ? lhs : push, (nj_s4)b->immediate);
        if (!lhs) rv_store(w, push, RV_SP_ARG, top);
        return;
    case 0x09: case 0x0a:
        rv_li(w, RV_T0, (nj_s4)b->immediate);
        rv_store(w, RV_T0, RV_SP_ARG, top);
        rv_store(w, RV_ZERO, RV_SP_ARG, top + 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, top + RV_SLOT_BYTES);
        return;
    case 0x0e: case 0x0f:
        rv_li(w, RV_T0, (nj_s4)b->immediate);
        rv_store(w, RV_ZERO, RV_SP_ARG, top);
        rv_store(w, RV_T0, RV_SP_ARG, top + 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, top + RV_SLOT_BYTES);
        return;
    case 0x59:
        rv_copy_slot(w, RV_SP_ARG, top, RV_SP_ARG, top - RV_SLOT_BYTES);
        return;
    case 0x5c:
        rv_copy_slot(w, RV_SP_ARG, top, RV_SP_ARG, top - 16);
        rv_copy_slot(w, RV_SP_ARG, top + RV_SLOT_BYTES, RV_SP_ARG, top - 8);
        return;
    case 0x5f:
        /* Swap both halves independently. */
        rv_load(w, RV_T0, RV_SP_ARG, top - 8);
        rv_load(w, RV_T1, RV_SP_ARG, top - 16);
        rv_store(w, RV_T0, RV_SP_ARG, top - 16);
        rv_store(w, RV_T1, RV_SP_ARG, top - 8);
        rv_load(w, RV_T0, RV_SP_ARG, top - 4);
        rv_load(w, RV_T1, RV_SP_ARG, top - 12);
        rv_store(w, RV_T0, RV_SP_ARG, top - 12);
        rv_store(w, RV_T1, RV_SP_ARG, top - 4);
        return;
    case 0x84:
        lhs = rv_input(w, RV_T0, RV_LOCALS_ARG, local);
        if (rv_imm12(b->immediate)) {
            rv_addi(w, lhs, lhs, b->immediate);
        } else {
            rv_li(w, RV_T1, (nj_s4)b->immediate);
            rv_r(w, 0x33u, 0u, 0u, lhs, lhs, RV_T1);
        }
        if (lhs == RV_T0) rv_store(w, lhs, RV_LOCALS_ARG, local);
        return;
    case 0x74:
        rv_load(w, RV_T0, RV_SP_ARG, top - 8);
        rv_r(w, 0x33u, 0x20u, 0u, RV_T0, RV_ZERO, RV_T0); /* sub */
        rv_store(w, RV_T0, RV_SP_ARG, top - 8);
        return;
    case 0x91: case 0x92: case 0x93: {
        int shift = op == 0x91u ? 24 : 16;
        rv_load(w, RV_T0, RV_SP_ARG, top - 8);
        rv_i(w, 0x13u, 1u, RV_T0, RV_T0, shift); /* slli */
        rv_i(w, 0x13u, 5u, RV_T0, RV_T0,
             shift | (op == 0x92u ? 0 : 0x400)); /* srli/srai */
        rv_store(w, RV_T0, RV_SP_ARG, top - 8);
        return;
    }
#if NJ_JIT_RV32_M
    case 0x6c: case 0x70: {
        /* The interpreter raises ArithmeticException from the Java PC when the
         * divisor is zero, so guard first and let it re-execute the bytecode. */
        rv_load(w, RV_T1, RV_SP_ARG, top - 8);
        rv_guard_zero(w, RV_T1, fault);
        rv_load(w, RV_T0, RV_SP_ARG, top - 16);
        rv_r(w, 0x33u, 1u, op == 0x6cu ? 4u : 6u,
             RV_T0, RV_T0, RV_T1);
        rv_store(w, RV_T0, RV_SP_ARG, top - 16);
        return;
    }
#endif
    case 0x2e: /* iaload: index, array -> value */
    case 0x32: /* aaload */
    case 0x33: /* baload */
    case 0x34: /* caload */
    case 0x35: { /* saload */
        unsigned f3 = 2u;      /* lw */
        unsigned shift = 2u;
        unsigned lo = NJ_ARRAY_T_INT, hi = lo;
        int slot = top - 16;
        unsigned rd = rv_pinned(w, RV_SP_ARG, slot);
        switch (op) {
        case 0x32: lo = hi = NJ_ARRAY_T_REF; break;
        case 0x33: lo = NJ_ARRAY_T_BOOLEAN; hi = NJ_ARRAY_T_BYTE;
                   f3 = 0u; shift = 0u; break;           /* lb */
        case 0x34: lo = hi = NJ_ARRAY_T_CHAR; f3 = 5u; shift = 1u; break;
        case 0x35: lo = hi = NJ_ARRAY_T_SHORT; f3 = 1u; shift = 1u; break;
        default: break;
        }
        rv_array_addr(w, slot, top - RV_SLOT_BYTES, shift, lo, hi, op == 0x33u, fault);
        if (!rd) rd = op == 0x33u ? RV_T1 : RV_T2;
        rv_load_mem(w, rd, f3, RV_T0, 0);
        if (op == 0x33u) {
            unsigned boolean_skip;
            /* The interpreter normalises boolean elements to 0/1, while byte
             * arrays expose the signed byte.  The aflags guard above left
             * RV_T2 = aflags - BOOLEAN, i.e. zero for a boolean array. */
            boolean_skip = rv_emit_skip_nonzero(w, RV_T2);
            rv_r(w, 0x33u, 0u, 3u, rd, RV_ZERO, rd);  /* sltu v,0 */
            if (!w->failed) {
                rv_patch_branch(w->buf, &w->fixups[boolean_skip], w->used);
            }
        }
        if (rd == RV_T1 || rd == RV_T2) rv_store(w, rd, RV_SP_ARG, slot);
        return;
    }
    case 0x4f: /* iastore */
    case 0x54: /* bastore */
    case 0x55: /* castore */
    case 0x56: { /* sastore: array, index, value (value on top) */
        unsigned f3 = 2u;      /* sw */
        unsigned shift = 2u;
        unsigned lo = NJ_ARRAY_T_INT, hi = lo;
        switch (op) {
        case 0x54: lo = NJ_ARRAY_T_BOOLEAN; hi = NJ_ARRAY_T_BYTE;
                   f3 = 0u; shift = 0u; break;           /* sb */
        case 0x55: lo = hi = NJ_ARRAY_T_CHAR; f3 = 1u; shift = 1u; break;
        case 0x56: lo = hi = NJ_ARRAY_T_SHORT; f3 = 1u; shift = 1u; break;
        default: break;
        }
        rv_array_addr(w, top - 24, top - 16, shift, lo, hi, 0, fault);
        rhs = rv_input(w, RV_T2, RV_SP_ARG, top - RV_SLOT_BYTES);
        rv_store_mem(w, f3, rhs, RV_T0, 0);
        return;
    }
    case 0xbe: { /* arraylength */
        lhs = rv_input(w, RV_T0, RV_SP_ARG, top - RV_SLOT_BYTES);
        rv_guard_receiver(w, lhs, top - RV_SLOT_BYTES, fault);
        rv_load_mem(w, lhs == RV_T0 ? RV_T1 : lhs, 2u, lhs, RV_OBJ_LENGTH);
        if (lhs == RV_T0) rv_store(w, RV_T1, RV_SP_ARG, top - RV_SLOT_BYTES);
        return;
    }
    case 0xb2: { /* getstatic -> value */
        const nj_field *f = b->field;
        int offset;
        if (!f || !vm) {
            w->failed = 1;
            return;
        }
        rv_static_prepare(w, b, fault);
        offset = rv_static_addr(w, vm, f);
        if (f->width == 2u) {
            rv_load_mem(w, RV_T1, 2u, RV_T0, offset);
            rv_store(w, RV_T1, RV_SP_ARG, top);
            rv_load_mem(w, RV_T1, 2u, RV_T0, offset + 4);
            rv_store(w, RV_T1, RV_SP_ARG, top + 4);
            rv_store(w, RV_ZERO, RV_SP_ARG, top + RV_SLOT_BYTES);
        } else {
            unsigned f3 = 2u; /* lw */
            unsigned rd = rv_pinned(w, RV_SP_ARG, top);
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) f3 = 0u;
            else if (f->ptype == NJ_PT_CHAR) f3 = 5u;
            else if (f->ptype == NJ_PT_SHORT) f3 = 1u;
            rv_load_mem(w, rd ? rd : RV_T1, f3, RV_T0, offset);
            if (!rd) rv_store(w, RV_T1, RV_SP_ARG, top);
        }
        return;
    }
    case 0xb3: { /* putstatic */
        const nj_field *f = b->field;
        int value_slot, offset;
        if (!f || !vm) {
            w->failed = 1;
            return;
        }
        value_slot = top - (int)f->width * RV_SLOT_BYTES;
        rv_static_prepare(w, b, fault);
        offset = rv_static_addr(w, vm, f);
        if (f->width == 2u) {
            rv_load(w, RV_T1, RV_SP_ARG, value_slot);
            rv_store_mem(w, 2u, RV_T1, RV_T0, offset);
            rv_load(w, RV_T1, RV_SP_ARG, value_slot + 4);
            rv_store_mem(w, 2u, RV_T1, RV_T0, offset + 4);
        } else {
            unsigned f3 = 2u; /* sw */
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) f3 = 0u;
            else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) f3 = 1u;
            rv_load(w, RV_T1, RV_SP_ARG, value_slot);
            rv_store_mem(w, f3, RV_T1, RV_T0, offset);
        }
        return;
    }
    case 0xb4: { /* getfield: receiver -> value */
        const nj_field *f = b->field;
        if (!f) {
            w->failed = 1;
            return;
        }
        rv_field_load(w, f, top, fault);
        return;
    }
    case 0xb5: { /* putfield: value, receiver */
        const nj_field *f = b->field;
        int value_slot;
        int receiver_slot;
        if (!f) {
            w->failed = 1;
            return;
        }
        value_slot = top - (int)f->width * RV_SLOT_BYTES;
        receiver_slot = value_slot - RV_SLOT_BYTES;
        lhs = rv_input(w, RV_T0, RV_SP_ARG, receiver_slot);
        rv_guard_receiver(w, lhs, receiver_slot, fault);
        if (f->width == 2u) {
            rhs = rv_input(w, RV_T1, RV_SP_ARG, value_slot);
            rv_store_mem(w, 2u, rhs, lhs, (int)f->offset);
            rv_load(w, RV_T1, RV_SP_ARG, value_slot + 4);
            rv_store_mem(w, 2u, RV_T1, lhs, (int)f->offset + 4);
        } else {
            unsigned funct3 = 2u; /* sw */
            rhs = rv_input(w, RV_T1, RV_SP_ARG, value_slot);
            if (f->ptype == NJ_PT_BOOLEAN || f->ptype == NJ_PT_BYTE) funct3 = 0u;
            else if (f->ptype == NJ_PT_CHAR || f->ptype == NJ_PT_SHORT) funct3 = 1u;
            rv_store_mem(w, funct3, rhs, lhs, (int)f->offset);
        }
        return;
    }
#if NJ_ENABLE_FLOAT && NJ_JIT_RV32_F
    case 0x62: case 0x66: case 0x6a: case 0x6e: case 0x76:
#if NJ_ENABLE_LONG && NJ_JIT_RV32_D
    case 0x63: case 0x67: case 0x6b: case 0x6f: case 0x77:
#endif
    {
        int is_double = (int)(op & 1u);
        int width = is_double ? 16 : 8;
        int is_neg = op == 0x76u || op == 0x77u;
        int dst = top - (is_neg ? width : width * 2);
        unsigned format = is_double ? 3u : 2u;
        rv_i(w, 0x07u, format, RV_FT0, RV_SP_ARG, dst); /* flw/fld */
        if (is_neg) {
            rv_r(w, 0x53u, 0x10u + (unsigned)is_double, 1u,
                 RV_FT0, RV_FT0, RV_FT0); /* fsgnjn.s/d preserves NaN bits */
        } else {
            rv_i(w, 0x07u, format, RV_FT1, RV_SP_ARG, top - width);
            /* add/sub/mul/div funct7 = 0/4/8/12 + format. rm=000 (RNE)
             * explicitly ignores the embedding application's dynamic frm. */
            funct7 = ((op - 0x62u) & ~1u) + (unsigned)is_double;
            rv_r(w, 0x53u, funct7, 0u, RV_FT0, RV_FT0, RV_FT1);
        }
        rv_store_op(w, 0x27u, format, RV_FT0, RV_SP_ARG, dst);
        /* Interpreter double arithmetic zeros only the padding's .bits;
         * dneg leaves its padding alone. The upper 32 bits are not a value. */
        if (is_double && !is_neg)
            rv_store(w, RV_ZERO, RV_SP_ARG, dst + RV_SLOT_BYTES);
        return;
    }
#endif
#if NJ_ENABLE_LONG
    case 0x85: /* i2l: retain low word, sign extend into high word */
        rv_load(w, RV_T0, RV_SP_ARG, top - RV_SLOT_BYTES);
        rv_i(w, 0x13u, 5u, RV_T0, RV_T0, 0x41f);
        rv_store(w, RV_T0, RV_SP_ARG, top - RV_SLOT_BYTES + 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, top);
        return;
    case 0x88: /* l2i: the low word is already in place */
        return;
    case 0x79: case 0x7b: case 0x7d:
        rv_long_shift(w, op, top - 3 * RV_SLOT_BYTES);
        return;
#if NJ_JIT_RV32_M
    case 0x69: { /* lmul, modulo 2^64 */
        int dst = top - 4 * RV_SLOT_BYTES, src = top - 2 * RV_SLOT_BYTES;
        rv_load(w, RV_T0, RV_SP_ARG, dst);
        rv_load(w, RV_T1, RV_SP_ARG, src);
        if (b->immediate) {
            /* The scan proved both operands were widened signed ints.
             * Keep the low and high products adjacent with matching sources. */
            rv_r(w, 0x33u, 1u, 1u, RV_T2, RV_T0, RV_T1); /* mulh */
            rv_r(w, 0x33u, 1u, 0u, RV_T3, RV_T0, RV_T1); /* mul */
            rv_store(w, RV_T3, RV_SP_ARG, dst);
            rv_store(w, RV_T2, RV_SP_ARG, dst + 4);
            rv_store(w, RV_ZERO, RV_SP_ARG, dst + RV_SLOT_BYTES);
            return;
        }
        rv_r(w, 0x33u, 1u, 3u, RV_T2, RV_T0, RV_T1); /* mulhu */
        rv_r(w, 0x33u, 1u, 0u, RV_T3, RV_T0, RV_T1);
        rv_load(w, RV_T0, RV_SP_ARG, dst + 4);
        rv_r(w, 0x33u, 1u, 0u, RV_T0, RV_T0, RV_T1);
        rv_r(w, 0x33u, 0u, 0u, RV_T2, RV_T2, RV_T0);
        rv_load(w, RV_T0, RV_SP_ARG, dst);
        rv_load(w, RV_T1, RV_SP_ARG, src + 4);
        rv_r(w, 0x33u, 1u, 0u, RV_T0, RV_T0, RV_T1);
        rv_r(w, 0x33u, 0u, 0u, RV_T2, RV_T2, RV_T0);
        rv_store(w, RV_T3, RV_SP_ARG, dst);
        rv_store(w, RV_T2, RV_SP_ARG, dst + 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, dst + RV_SLOT_BYTES);
        return;
    }
#endif
    case 0x61: case 0x65: case 0x7f: case 0x81: case 0x83: {
        /* Each category-2 value is a little-endian pair of words in the
         * first slot, followed by a padding slot. Keep carry/borrow out
         * of the register cache and use the normal pinned slot accessors. */
        int dst = top - 4 * RV_SLOT_BYTES, src = top - 2 * RV_SLOT_BYTES;
        int arithmetic = op == 0x61u || op == 0x65u;
        funct7 = op == 0x65u ? 0x20u : 0u;
        funct3 = op == 0x7fu ? 7u : op == 0x81u ? 6u : op == 0x83u ? 4u : 0u;
        rv_load(w, RV_T0, RV_SP_ARG, dst);
        rv_load(w, RV_T1, RV_SP_ARG, src);
        rv_r(w, 0x33u, funct7, funct3, RV_T2, RV_T0, RV_T1);
        if (arithmetic) {
            if (op == 0x61u)
                rv_r(w, 0x33u, 0u, 3u, RV_T3, RV_T2, RV_T0); /* carry: sum < lhs */
            else
                rv_r(w, 0x33u, 0u, 3u, RV_T3, RV_T0, RV_T1); /* borrow: lhs < rhs */
        }
        rv_store(w, RV_T2, RV_SP_ARG, dst);
        rv_load(w, RV_T0, RV_SP_ARG, dst + 4);
        rv_load(w, RV_T1, RV_SP_ARG, src + 4);
        rv_r(w, 0x33u, funct7, funct3, RV_T0, RV_T0, RV_T1);
        if (arithmetic) rv_r(w, 0x33u, funct7, 0u, RV_T0, RV_T0, RV_T3);
        rv_store(w, RV_T0, RV_SP_ARG, dst + 4);
        rv_store(w, RV_ZERO, RV_SP_ARG, dst + RV_SLOT_BYTES);
        return;
    }
    case 0x94: { /* lcmp: signed high words, then unsigned low words */
        int dst = top - 4 * RV_SLOT_BYTES, src = top - 2 * RV_SLOT_BYTES;
        unsigned skip;
        rv_load(w, RV_T0, RV_SP_ARG, dst + 4);
        rv_load(w, RV_T1, RV_SP_ARG, src + 4);
        rv_r(w, 0x33u, 0u, 2u, RV_T2, RV_T1, RV_T0);
        rv_r(w, 0x33u, 0u, 2u, RV_T3, RV_T0, RV_T1);
        rv_r(w, 0x33u, 0x20u, 0u, RV_T2, RV_T2, RV_T3);
        skip = rv_emit_skip_nonzero(w, RV_T2);
        rv_load(w, RV_T0, RV_SP_ARG, dst);
        rv_load(w, RV_T1, RV_SP_ARG, src);
        rv_r(w, 0x33u, 0u, 3u, RV_T2, RV_T1, RV_T0);
        rv_r(w, 0x33u, 0u, 3u, RV_T3, RV_T0, RV_T1);
        rv_r(w, 0x33u, 0x20u, 0u, RV_T2, RV_T2, RV_T3);
        if (!w->failed) rv_patch_branch(w->buf, &w->fixups[skip], w->used);
        rv_forget_values(w);
        rv_store(w, RV_T2, RV_SP_ARG, dst);
        return;
    }
#endif
    case 0x60: break;
    case 0x64: funct7 = 0x20u; break;
#if NJ_JIT_RV32_M
    case 0x68: funct7 = 1u; break;
#endif
    case 0x78: funct3 = 1u; break;
    case 0x7a: funct7 = 0x20u; funct3 = 5u; break;
    case 0x7c: funct3 = 5u; break;
    case 0x7e: funct3 = 7u; break;
    case 0x80: funct3 = 6u; break;
    case 0x82: funct3 = 4u; break;
    default:
        w->failed = 1;
        return;
    }
#if NJ_JIT_RV32_REG_CACHE
    if (rv_at(w, RV_T0, RV_SP_ARG, top - 8)) {
        /* Do not destroy a cached right operand while loading the left one. */
        lhs = RV_T1;
        rhs = RV_T0;
    }
#endif
    lhs = rv_input(w, lhs, RV_SP_ARG, top - 16);
    rhs = rv_input(w, rhs, RV_SP_ARG, top - 8);
    /* RV32 shifts mask rs2 to 5 bits. DIV/REM also implement Java's
     * INT_MIN / -1 overflow result; a zero divisor faults before execution. */
    if (lhs != RV_T0 && lhs != RV_T1) {
        rv_r(w, 0x33u, funct7, funct3, lhs, lhs, rhs);
    } else {
        rv_r(w, 0x33u, funct7, funct3, RV_T0, lhs, rhs);
        rv_store(w, RV_T0, RV_SP_ARG, top - 16);
    }
}

/* ---- block assembly -------------------------------------------------- */

/* A decoded window plus the branch bookkeeping the emitter needs. Scanning is
 * shared by analyze (metadata only) and compile (metadata + code) so a compiled
 * block and its analyzed twin never disagree. */
typedef struct rv_scan {
    rv_bytecode ins[NJ_JIT_MAX_BLOCK_INSNS];
    nj_u4 pcs[NJ_JIT_MAX_BLOCK_INSNS];
    int delta[NJ_JIT_MAX_BLOCK_INSNS];       /* operand depth before the insn */
    nj_u1 label[NJ_JIT_MAX_BLOCK_INSNS];     /* branch target instructions    */
    nj_u1 br_kind[NJ_JIT_MAX_BLOCK_INSNS];   /* RV_BR_*                       */
    nj_u2 br_target[NJ_JIT_MAX_BLOCK_INSNS]; /* label index / exit index      */
    nj_u1 fault_of[NJ_JIT_MAX_BLOCK_INSNS];  /* fault index, RV_NO_FAULT      */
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
} rv_scan;

enum {
    RV_BR_NONE = 0u,
    RV_BR_INTERNAL = 1u,
    RV_BR_EXIT = 2u,
    RV_BR_BACK = 3u,
    RV_NO_FAULT = 0xffu
};

/* A quantum can resume in the middle of a short, register-mapped loop.
 * Compiling a tail jump there would duplicate the loop's existing back
 * edge. Count the prefix up to the first limit, without another rv_scan. */
static int rv_split_loop(nj_vm *vm, const nj_method *m, nj_u4 target,
                         nj_u4 start, unsigned insns, unsigned faults)
{
    while (target < start) {
        rv_bytecode b;
        if (!rv_decode(vm, m, target, &b)) return 0;
        target += b.length;
        if (++insns >= NJ_JIT_MAX_BLOCK_INSNS) return 1; /* plus the branch */
        if (b.guarding && ++faults > NJ_JIT_MAX_FAULTS) return 1;
    }
    return 0;
}

static int rv_scan_build(nj_vm *vm, const nj_method *m, nj_u4 pc, rv_scan *s)
{
    nj_u4 pos = pc;
    int depth = 0;
    int min_stack = 0;
    int max_growth = 0;
    unsigned n = 0u;
    unsigned njumps = 0u;
    unsigned nfaults = 0u;
    unsigned i;
    int loop = 0;

    memset(s, 0, sizeof(*s));
    s->start = pc;
    while (pos < m->code_len && n < NJ_JIT_MAX_BLOCK_INSNS) {
        rv_bytecode b;
        int delta, required, growth;

        if (!rv_decode(vm, m, pos, &b)) break;
        if (b.guarding && nfaults >= NJ_JIT_MAX_FAULTS) break;
        /* A throwing division may not follow mutations: the interpreter has to
         * observe the incoming stack when it re-executes the instruction. */
        if ((b.op == 0x6cu || b.op == 0x70u) && n != 0u) break;
        /* A forward branch must land on the instruction it was recorded with
         * the same operand depth, or the block is not a single-entry region. */
        for (i = 0u; i < njumps; ++i) {
            if (!s->jump_back[i] && s->jump_target[i] == pos &&
                s->jump_delta[i] != depth) {
                return 0;
            }
        }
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
            if (NJ_JIT_RV32_CHAIN && NJ_JIT_MAX_EXITS >= 2 &&
                b.target < s->start) {
                /* The loop spans several windows. Leave through a signed
                 * external exit; never jump into the middle of this block.
                 * If earlier branches may exhaust the table, preserve the
                 * old compilable prefix ending just before this branch. */
                unsigned reserved = 1u + (unsigned)loop;
                for (i = 0; i < njumps; ++i)
                    if (s->jump_target[i] >= pos + b.length) ++reserved;
                if (reserved >= NJ_JIT_MAX_EXITS ||
                    !rv_split_loop(vm, m, b.target, s->start, n, nfaults)) break;
                s->jump_back[njumps] = 0u;
            } else if (b.target < pos) {
                /* Only a loop back to the entry with an empty operand stack is
                 * bounded by the block's own budget check. */
                if (b.target != s->start || delta != 0) {
                    if (n > 0u) break;
                    return 0;
                }
                s->jump_back[njumps] = 1u;
                loop = 1;
            } else if (b.target == pos) {
                if (n > 0u) break;
                return 0; /* one-instruction infinite loop */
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
            s->fault_of[n] = RV_NO_FAULT;
        }
        n++;
        pos = (nj_u4)(pos + b.length);
        depth = delta;
        min_stack = required;
        max_growth = growth;
        if (b.branch && b.target < s->start) break;
        if (b.op == 0x6cu || b.op == 0x70u) break;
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

    /* exits[0] is the end of the straight-line window. */
    s->block.exits[0].pc_off = (nj_u2)(s->end - s->start);
    s->block.exits[0].sp_delta = (nj_s2)s->final_delta;
    s->block.nexits = 1u;

    for (i = 0u; i < njumps; ++i) {
        unsigned insn = s->jump_insn[i];
        if (s->jump_back[i]) {
            s->br_kind[insn] = (nj_u1)RV_BR_BACK;
            s->label[0] = 1u;
            continue;
        }
        if (s->jump_target[i] < s->start || s->jump_target[i] >= s->end) {
            int exit = nj_jit_record_exit(&s->block, s->start,
                                          s->jump_target[i], s->jump_delta[i]);
            if (exit < 0) return 0;
            s->br_kind[insn] = (nj_u1)RV_BR_EXIT;
            s->br_target[insn] = (nj_u2)exit;
        } else {
            unsigned k;
            int found = 0;
            for (k = 0u; k < n; ++k) {
                if (s->pcs[k] == s->jump_target[i]) {
                    s->label[k] = 1u;
                    s->br_kind[insn] = (nj_u1)RV_BR_INTERNAL;
                    s->br_target[insn] = (nj_u2)k;
                    found = 1;
                    break;
                }
            }
            if (!found) return 0; /* target is not an instruction boundary */
        }
    }
    if (loop) {
        int exit = nj_jit_record_exit(&s->block, s->start, s->start, 0);
        if (exit < 0) return 0;
        s->budget_exit = (unsigned)exit;
        s->label[0] = 1u;
    }
    for (i = 0u; i < n; ++i) {
#if NJ_ENABLE_LONG && NJ_JIT_RV32_M
        /* i2l, iload, i2l, lmul. The decoder normalizes compact and wide
         * iloads. A jump past the first conversion could bring a full long
         * into the product, so wait until all incoming edges are known. */
        if (i >= 3u && s->ins[i].op == 0x69u &&
            s->ins[i-1u].op == 0x85u && s->ins[i-2u].op == 0x15u &&
            s->ins[i-3u].op == 0x85u &&
            !s->label[i] && !s->label[i-1u] && !s->label[i-2u])
            s->ins[i].immediate = 1;
#endif
        if (s->fault_of[i] != RV_NO_FAULT &&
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

static int rv_analyze_impl(nj_vm *vm, const nj_method *m, nj_u4 pc,
                           nj_jit_block *out)
{
    rv_scan scan;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!m || !m->code || pc >= m->code_len ||
        sizeof(nj_value) != RV_SLOT_BYTES || m->code_len - pc > 0xffffu)
        return 0;
    if (!rv_scan_build(vm, m, pc, &scan)) return 0;
    *out = scan.block;
    return 1;
}

int nj_rv32_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_jit_block *out)
{
    return rv_analyze_impl(vm, m, pc, out);
}

/* ---- emission -------------------------------------------------------- */

static void rv_emit_jump(rv_writer *w, unsigned kind, unsigned target)
{
    /* beq zero, zero: an unconditional branch that reuses the B-type fixup. */
    rv_branch(w, 0u, RV_ZERO, RV_ZERO, kind, target);
}

/* Take the branch at instruction `insn`, popping its operands. The completed-
 * bytecode counter is advanced before either path leaves the instruction. */
static void rv_emit_branch(rv_writer *w, const rv_scan *s, unsigned insn)
{
    const rv_bytecode *b = &s->ins[insn];
    int top = s->delta[insn] * RV_SLOT_BYTES;
    unsigned kind, target;
    unsigned f3 = 0u, rs1 = RV_ZERO, rs2 = RV_ZERO;

    if (s->br_kind[insn] == RV_BR_BACK) {
        kind = RV_FIX_LABEL;
        target = 0u;
    } else if (s->br_kind[insn] == RV_BR_INTERNAL) {
        kind = RV_FIX_LABEL;
        target = s->br_target[insn];
    } else {
        kind = RV_FIX_EXIT;
        target = s->br_target[insn];
    }

    if (b->branch == 2) { /* goto */
        rv_emit_jump(w, kind, target);
        return;
    }
    /* The lower slot holds the left operand, including for if_icmpgt/le. */
    unsigned lhs = rv_input(w, RV_T0, RV_SP_ARG, top - b->need * RV_SLOT_BYTES);
    unsigned rhs = b->need == 2 ?
        rv_input(w, RV_T1, RV_SP_ARG, top - RV_SLOT_BYTES) : RV_ZERO;

    switch (b->op) {
    case 0x99: f3 = 0u; rs1 = lhs; rs2 = RV_ZERO; break; /* ifeq  */
    case 0x9a: f3 = 1u; rs1 = lhs; rs2 = RV_ZERO; break; /* ifne  */
    case 0x9b: f3 = 4u; rs1 = lhs; rs2 = RV_ZERO; break; /* iflt */
    case 0x9c: f3 = 5u; rs1 = lhs; rs2 = RV_ZERO; break; /* ifge  */
    case 0x9d: f3 = 4u; rs1 = RV_ZERO; rs2 = lhs; break; /* ifgt */
    case 0x9e: f3 = 5u; rs1 = RV_ZERO; rs2 = lhs; break; /* ifle */
    case 0x9f: f3 = 0u; rs1 = lhs; rs2 = rhs; break; /* if_icmpeq */
    case 0xa0: f3 = 1u; rs1 = lhs; rs2 = rhs; break; /* if_icmpne */
    case 0xa1: f3 = 4u; rs1 = lhs; rs2 = rhs; break; /* if_icmplt */
    case 0xa2: f3 = 5u; rs1 = lhs; rs2 = rhs; break; /* if_icmpge */
    case 0xa3: f3 = 4u; rs1 = rhs; rs2 = lhs; break; /* if_icmpgt */
    case 0xa4: f3 = 5u; rs1 = rhs; rs2 = lhs; break; /* if_icmple */
    case 0xa5: f3 = 0u; rs1 = lhs; rs2 = rhs; break; /* if_acmpeq */
    case 0xa6: f3 = 1u; rs1 = lhs; rs2 = rhs; break; /* if_acmpne */
    case 0xc6: f3 = 0u; rs1 = lhs; rs2 = RV_ZERO; break; /* ifnull    */
    case 0xc7: f3 = 1u; rs1 = lhs; rs2 = RV_ZERO; break; /* ifnonnull */
    default: w->failed = 1; return;
    }
    rv_branch(w, f3, rs1, rs2, kind, target);
}

#if NJ_JIT_RV32_LOOP_REGS
/* Local offsets are checked by rv_decode and fit a signed 12-bit displacement.
 * One iinc counts as a load and a store. Prefer slots used repeatedly, with
 * stable tie-breaking so that the emitted code is deterministic. */
static void rv_plan_pins(rv_pins *p, const rv_scan *s)
{
    nj_u2 uses[2048 / RV_SLOT_BYTES] = {0};
    unsigned i, last = 0u;
    if (!s->loop || s->min_stack != 0 || !s->max_growth) return;
    for (i = 0; i < s->n; ++i) {
        const rv_bytecode *b = &s->ins[i];
        unsigned op = b->op;
        /* These use direct FP loads/stores, bypassing rv_load/rv_store. */
        if ((op >= 0x62u && op <= 0x6fu && (op & 2u)) ||
            op == 0x76u || op == 0x77u) return;
        if ((op >= 0x15u && op <= 0x19u) ||
            (op >= 0x36u && op <= 0x3au) || op == 0x84u) {
            unsigned end = b->local + (b->need == 2 || b->change == 2 ? 2u : 1u);
            if (end > last) last = end;
            uses[b->local] += op == 0x84u ? 2u : 1u;
        }
    }
    p->local_end = last * RV_SLOT_BYTES;
    p->stack_count = s->max_growth < RV_LOOP_STACK ?
                     (unsigned)s->max_growth : RV_LOOP_STACK;
    p->count = p->stack_count;
    while (p->count < RV_LOOP_REGS) {
        unsigned best = 0u;
        for (i = 1u; i < last; ++i)
            if (uses[i] > uses[best]) best = i;
        if (!uses[best]) break;
        p->local[p->count++] = (nj_u1)best;
        uses[best] = 0;
    }
}
#endif

/* Seed even conditionally written words, including dead stack slots. Every
 * exit then spills the same mapping without per-edge liveness information.
 * Raw memory operations here deliberately bypass the pin lookup. */
static void rv_sync_pins(rv_writer *w, int spill)
{
    const rv_pins *p = &w->pins;
    unsigned i;
    for (i = 0; i < p->count; ++i) {
        int stack = i < p->stack_count;
        unsigned base = stack ? RV_SP_ARG : RV_LOCALS_ARG;
        int off = (int)(stack ? i : p->local[i]) * RV_SLOT_BYTES;
        if (spill) rv_store_op(w, 0x23u, 2u, rv_pin_reg[i], base, off);
        else rv_i(w, 0x03u, 2u, rv_pin_reg[i], base, off);
    }
}

#if NJ_JIT_RV32_CHAIN_ACTIVE
/* Select one edge per split window. An ordinary loop already checks its
 * own budget and can use a6 for a pinned slot. Avoid adding a stub at
 * returns, calls and unsupported destinations. If fallthrough has no
 * candidate, try an already emitted taken edge with a useful destination. */
static nj_u1 rv_link_exit(const rv_scan *s, const nj_method *m)
{
    unsigned i;
    if (s->loop) return 0;
    for (i = 1; i < s->block.nexits; ++i) {
        if (s->block.exits[i].pc_off < 0) return (nj_u1)(i + 1u);
    }
    if (s->end < m->code_len && nj_jit_opcode_candidate(m->code[s->end]))
        return s->n == NJ_JIT_MAX_BLOCK_INSNS ||
               s->block.nfaults == NJ_JIT_MAX_FAULTS;
    for (i = 1; i < s->block.nexits; ++i) {
        nj_u4 pc = s->start + (nj_u4)s->block.exits[i].pc_off;
        nj_u4 target = nj_jit_follow_goto(m, pc);
        if (target < m->code_len && m->code_len - target >= NJ_JIT_MIN_BLOCK_INSNS &&
            nj_jit_opcode_candidate(m->code[target]))
            return (nj_u1)(i + 1u);
    }
    return 0;
}

/* a0/a1/a2 already hold the frame bases and budget. A failed check takes
 * the ordinary return stub, which needs only the completed count in a3.
 * Keep ra intact across arbitrarily many hops. No C calls, native stack
 * growth, executable rewrites or instruction-cache flushes on a link. */
static void rv_emit_link(rv_writer *w, const nj_jit_block *b, unsigned exit,
                         int follow_goto)
{
    unsigned first = w->nfixups, i;
    int delta = b->exits[exit].sp_delta * RV_SLOT_BYTES;
    rv_forget_values(w);
    rv_move(w, RV_T0, RV_A6);
    rv_branch(w, 0u, RV_T0, RV_ZERO, RV_FIX_SKIP, 0u);
    rv_i(w, 0x03u, 2u, RV_T1, RV_T0, offsetof(nj_jit_chain, entry));
    rv_i(w, 0x03u, 2u, RV_T1, RV_T1, offsetof(nj_jit_entry, link));
    rv_branch(w, 0u, RV_T1, RV_ZERO, RV_FIX_SKIP, 0u);
    if (w->counter) rv_r(w, 0x33u, 0x20u, 0u, RV_A2, RV_A2, RV_A3);
    else rv_addi(w, RV_A2, RV_A2, -(int)b->insns);
    rv_i(w, 0x03u, 5u, RV_T2, RV_T1, offsetof(nj_jit_entry, block.insns)); /* lhu */
    if (follow_goto) rv_addi(w, RV_T2, RV_T2, 1);
    rv_branch(w, 6u, RV_A2, RV_T2, RV_FIX_SKIP, 0u);
    if (follow_goto) rv_addi(w, RV_A2, RV_A2, -1);
    if (delta) rv_addi(w, RV_SP_ARG, RV_SP_ARG, delta);
    /* The current window guarantees the adjusted sp is within the frame.
     * Check both available slot counts against the next window's needs. */
    rv_i(w, 0x03u, 2u, RV_T2, RV_T0, offsetof(nj_jit_chain, stack));
    rv_r(w, 0x33u, 0x20u, 0u, RV_T2, RV_SP_ARG, RV_T2);
    rv_i(w, 0x13u, 5u, RV_T2, RV_T2, 3);
    rv_i(w, 0x03u, 2u, RV_T3, RV_T1, offsetof(nj_jit_entry, block.min_stack));
    rv_branch(w, 6u, RV_T2, RV_T3, RV_FIX_SKIP, 0u);
    rv_i(w, 0x03u, 2u, RV_T2, RV_T0, offsetof(nj_jit_chain, limit));
    rv_r(w, 0x33u, 0x20u, 0u, RV_T2, RV_T2, RV_SP_ARG);
    rv_i(w, 0x13u, 5u, RV_T2, RV_T2, 3);
    rv_i(w, 0x03u, 2u, RV_T3, RV_T1, offsetof(nj_jit_entry, block.max_growth));
    rv_branch(w, 6u, RV_T2, RV_T3, RV_FIX_SKIP, 0u);
    rv_store(w, RV_T1, RV_T0, offsetof(nj_jit_chain, entry));
    rv_store(w, RV_SP_ARG, RV_T0, offsetof(nj_jit_chain, sp));
    rv_store(w, RV_A2, RV_T0, offsetof(nj_jit_chain, budget));
    rv_i(w, 0x03u, 2u, RV_A3, RV_T0, offsetof(nj_jit_chain, hops));
    rv_addi(w, RV_A3, RV_A3, 1);
    rv_store(w, RV_A3, RV_T0, offsetof(nj_jit_chain, hops));
    rv_move(w, RV_A3, RV_T0);
    rv_i(w, 0x03u, 2u, RV_T1, RV_T1, offsetof(nj_jit_entry, code));
    rv_i(w, 0x67u, 0u, RV_ZERO, RV_T1, 0); /* jalr zero, target, 0 */
    if (w->failed) return;
    for (i = first; i < w->nfixups; ++i)
        rv_patch_branch(w->buf, &w->fixups[i], w->used);
    rv_forget_values(w);
}
#endif

static int rv_emit_block(nj_vm *vm, const nj_method *m, rv_writer *w,
                         const rv_scan *s, nj_size capacity)
{
    const nj_jit_block *block = &s->block;
    nj_size label_at[NJ_JIT_MAX_BLOCK_INSNS];
    nj_size exit_at[NJ_JIT_MAX_EXITS];
    nj_size fault_at[NJ_JIT_MAX_FAULTS];
    nj_size reserve, writeback = 0, reject = 0;
    unsigned i;
    int pinned = w->pins.count != 0;
    unsigned result = pinned ? RV_T2 : RV_SP_ARG;
    (void)m;

    for (i = 0u; i < (unsigned)NJ_JIT_MAX_BLOCK_INSNS; ++i) {
        label_at[i] = RV_NO_LABEL;
    }
    /* Stub bytes are budgeted up front so the instruction stream can never
     * crowd out the exits it branches to. */
    reserve = 16u * ((nj_size)block->nexits + (nj_size)block->nfaults) + 16u;
    if (capacity <= reserve + 8u) return 0;
    if (w->used > capacity - reserve) return 0;
    w->capacity = capacity - reserve;

#if NJ_JIT_RV32_CHAIN_ACTIVE
    if (block->link_exit) rv_move(w, RV_A6, RV_A3);
#endif
    if (s->njumps != 0u) {
        w->counter = 1;
        rv_li(w, RV_A3, 0); /* completed = 0 */
    }
    w->loop = s->loop ? 1 : 0;
    if (s->loop) {
        /* Hoist the invariant window size out of the back edge. Check before
         * subtracting so even a direct call with budget < insns returns zero
         * completed bytecodes without touching the frame. The body does not
         * use a2, so each iteration needs only an unsigned comparison. */
        rv_li(w, RV_T4, (nj_s4)s->n);
        rv_branch(w, 6u, RV_A2, RV_T4,
                  pinned ? RV_FIX_REJECT : RV_FIX_EXIT, s->budget_exit);
        rv_addi(w, RV_A2, RV_A2, -(int)s->n);
        if (pinned) {
            if (w->pins.local_end) {
                /* VM frames are disjoint. For a direct ABI call where locals
                 * overlap the operand window, hand off before touching either.
                 * Unsigned (sp - locals + span - 1) < local_end + span - 1
                 * covers overlaps in both address orders, excluding adjacency. */
                int bias = s->max_growth * RV_SLOT_BYTES - 1;
                rv_r(w, 0x33u, 0x20u, 0u, RV_T0, RV_SP_ARG, RV_LOCALS_ARG);
                rv_addi(w, RV_T0, RV_T0, bias);
                rv_li(w, RV_T1, (nj_s4)w->pins.local_end + bias);
                rv_branch(w, 6u, RV_T0, RV_T1, RV_FIX_REJECT, 0u);
            }
            rv_sync_pins(w, 0);
        }
    }

    for (i = 0u; i < s->n; ++i) {
        /* The fall-through path counts its preceding run before the label;
         * a taken edge has already counted its own run and skips this add. */
        if (s->label[i]) rv_flush_count(w);
        if (i == 0u && s->loop != 0) {
            label_at[0] = w->used;
            /* completed <= budget - window size admits one whole window. */
            rv_branch(w, 6u, RV_A2, RV_A3, RV_FIX_EXIT, s->budget_exit);
            rv_forget_values(w);
            rv_reset_values(w);
        } else if (s->label[i]) {
            label_at[i] = w->used;
            rv_forget_values(w);
            rv_reset_values(w);
        }
        if (s->ins[i].branch != 0) {
            if (w->counter) ++w->pending; /* the branch itself completes */
            rv_flush_count(w);
            rv_emit_branch(w, s, i);
        } else {
            unsigned fault = s->fault_of[i] == RV_NO_FAULT ?
                             0u : (unsigned)s->fault_of[i];
            rv_emit(vm, w, &s->ins[i], s->delta[i], fault);
            rv_track_values(w, &s->ins[i], s->delta[i]);
            if (w->counter) ++w->pending;
        }
        if (w->failed) return 0;
    }

    w->capacity = capacity;
    rv_flush_count(w);
    /* Keep a0 as the frame base until the shared writeback. */
    /* Success result = (completed << 4) | exit_index. */
    for (i = 0u; i < (unsigned)block->nexits; ++i) {
        exit_at[i] = w->used;
#if NJ_JIT_RV32_CHAIN_ACTIVE
        if (block->link_exit == i + 1u) {
            nj_u4 pc = s->start + (nj_u4)block->exits[i].pc_off;
            rv_emit_link(w, block, i, nj_jit_follow_goto(m, pc) != pc);
        }
#endif
        if (w->counter) {
            rv_i(w, 0x13u, 1u, result, RV_A3, (int)NJ_JIT_EXIT_SHIFT);
            if (i != 0u) {
                rv_i(w, 0x13u, 6u, result, result, (int)i); /* ori */
            }
        } else {
            rv_li(w, RV_SP_ARG,
                  (nj_s4)(((nj_u4)block->insns << NJ_JIT_EXIT_SHIFT) |
                          (nj_u4)i));
        }
        if (pinned) rv_emit_jump(w, RV_FIX_RETURN, 0u);
        else rv_ret(w);
    }
    /* The fault word includes the live completed count. */
    for (i = 0u; i < (unsigned)block->nfaults; ++i) {
        fault_at[i] = w->used;
        if (w->counter) {
            unsigned tag = pinned ? RV_T2 : RV_T5;
            rv_li(w, tag, (nj_s4)(NJ_JIT_FAULT_BIT |
                                  ((nj_u4)i << NJ_JIT_FAULT_INDEX_SHIFT)));
            rv_r(w, 0x33u, 0u, 6u, result, tag, RV_A3);
        } else {
            rv_li(w, RV_SP_ARG,
                  (nj_s4)rv_fault_word(i, (nj_u4)s->fault_completed[i]));
        }
        if (pinned) rv_emit_jump(w, RV_FIX_RETURN, 0u);
        else rv_ret(w);
    }
    if (pinned) {
        writeback = w->used;
        rv_sync_pins(w, 1);
        rv_move(w, RV_SP_ARG, result);
        rv_ret(w);
        reject = w->used;
        rv_li(w, RV_SP_ARG, (nj_s4)s->budget_exit);
        rv_ret(w);
    }
    if (w->failed) return 0;

    for (i = 0u; i < w->nfixups; ++i) {
        const rv_fixup *f = &w->fixups[i];
        nj_size target;
        if (f->kind == RV_FIX_SKIP) continue; /* patched during emission */
        if (f->kind == RV_FIX_RETURN) {
            target = writeback;
        } else if (f->kind == RV_FIX_REJECT) {
            target = reject;
        } else if (f->kind == RV_FIX_FAULT) {
            if (f->target >= block->nfaults) return 0;
            target = fault_at[f->target];
        } else if (f->kind == RV_FIX_EXIT) {
            if (f->target >= block->nexits) return 0;
            target = exit_at[f->target];
        } else if (f->kind == RV_FIX_LABEL) {
            if (f->target >= s->n || label_at[f->target] == RV_NO_LABEL) {
                return 0;
            }
            target = label_at[f->target];
        } else {
            return 0;
        }
        /* B-immediates are signed 13-bit byte offsets, even when the
         * configured code buffer exceeds 4 KiB. Never truncate a far edge. */
        if (target > f->at ? target - f->at > 4094u :
                             f->at - target > 4096u) return 0;
        rv_patch_branch(w->buf, f, target);
    }
    return 1;
}

static int rv_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                      nj_size capacity, nj_jit_block *out, int chain)
{
    rv_scan scan;
    rv_writer w;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!m || !m->code || !buf || pc >= m->code_len ||
        sizeof(nj_value) != RV_SLOT_BYTES || m->code_len - pc > 0xffffu)
        return 0;
    if (capacity > NJ_JIT_MAX_CODE_BYTES) capacity = NJ_JIT_MAX_CODE_BYTES;
    if (!rv_scan_build(vm, m, pc, &scan)) return 0;
#if NJ_JIT_RV32_CHAIN_ACTIVE
    if (chain) scan.block.link_exit = rv_link_exit(&scan, m);
#else
    (void)chain;
#endif
    memset(&w, 0, sizeof(w));
    w.buf = buf;
#if NJ_JIT_RV32_LOOP_REGS
    if (scan.loop) rv_plan_pins(&w.pins, &scan);
#endif
    if (!rv_emit_block(vm, m, &w, &scan, capacity)) {
        /* A larger prologue or an extra exit must not cost us a block. */
        if (!w.pins.count && !scan.block.link_exit) return 0;
        scan.block.link_exit = 0;
        memset(&w, 0, sizeof(w));
        w.buf = buf;
        if (!rv_emit_block(vm, m, &w, &scan, capacity)) return 0;
    }
    if (w.used > capacity || w.failed) return 0;
    scan.block.size = w.used;
    *out = scan.block;
    return 1;
}

int nj_rv32_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                    nj_size capacity, nj_jit_block *out)
{
    return rv_compile(vm, m, pc, buf, capacity, out, 0);
}

#if NJ_JIT_RV32_CHAIN_ACTIVE
int nj_rv32_compile_chain(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                          nj_size capacity, nj_jit_block *out)
{
    return rv_compile(vm, m, pc, buf, capacity, out, 1);
}
#endif
#endif /* NJ_ENABLE_JIT */
