/* Shared baseline-JIT/backend boundary. No backend owns VM state. */
#ifndef NJ_JIT_INTERNAL_H
#define NJ_JIT_INTERNAL_H

#include "nj_internal.h"

#if NJ_ENABLE_JIT
#include "nj2me/nj_jit.h"

/* One bounded block. Stack requirements are relative to its incoming sp;
 * native code only touches frame slots and caller-saved registers. It never
 * calls C, allocates, throws, or changes frames.
 *
 * A block is a straight-line window plus, optionally, taken branches and
 * bounded back edges (loops). It always leaves through one of block->exits:
 * exits[0] is the end of the window, other exits are taken branches
 * that leave it and the quantum-budget check on a loop back edge. A successful
 * run returns
 *
 *     (completed << NJ_JIT_EXIT_SHIFT) | exit_index
 *
 * where `completed` counts the bytecodes finished on this run and is never
 * more than the budget argument (nor less than 1 when exit_index is softless),
 * and `exit_index` selects the exit. Straight-line blocks always return
 * exit 0 and completed == insns unless a capacity-limited prefix shortened
 * them; a loop block completes whole iterations and can return from the
 * budget exit with completed > insns.
 *
 * A block may name up to NJ_JIT_MAX_FAULTS instructions whose guards can fail
 * at run time (null receiver, null/bounds/kind on an array, zero divisor).
 * Such a guard must jump to the block's fault exit *before* the instruction's
 * first side effect, and the exit returns
 *
 *     NJ_JIT_FAULT_BIT | (fault_index << 24) | completed
 *
 * where `completed` counts the bytecodes finished before the fault. The C
 * caller then sets pc to entry_pc + faults[i].pc_off, resets the operand stack
 * to entry_sp + faults[i].sp_delta, and lets the interpreter execute that
 * instruction again - so the Java-level exception and its PC come from the
 * interpreter, exactly as in a purely interpreted run. When the block cannot
 * stay inside NJ_JIT_MAX_FAULTS it ends before the next faulting instruction.
 *
 * A block that enters a back edge keeps its own bytecode counter and checks
 * `budget - completed >= insns` before every iteration, so native execution
 * always returns to the interpreter after at most `budget` bytecodes. */
typedef struct nj_jit_fault {
    nj_u2 pc_off;   /* faulting bytecode pc, relative to the block entry pc */
    nj_s2 sp_delta; /* operand stack at that pc, relative to incoming sp     */
} nj_jit_fault;

typedef struct nj_jit_exit {
    nj_s4 pc_off;   /* signed bytecode pc offset; negative resumes before entry */
    nj_s2 sp_delta; /* operand stack there, relative to incoming sp          */
} nj_jit_exit;

typedef struct nj_jit_block {
    nj_u4 next_pc;      /* pc after the straight-line window (exits[0])     */
    /* The window is capped at 128 instructions. Its stack delta already
     * fits in exits[0]. Packing both pays for the RV32 successor pointer. */
    nj_u2 insns;
    nj_s2 stack_delta;  /* exits[0].sp_delta                               */
    int min_stack;
    int max_growth;
    nj_size size;
    nj_u1 nfaults;
    nj_u1 nexits;
    nj_u1 loop;         /* 1 when the block revisits a back edge           */
    nj_u1 link_exit;    /* preferred native successor: exit index + 1, or 0 */
    nj_jit_fault faults[NJ_JIT_MAX_FAULTS];
    nj_jit_exit exits[NJ_JIT_MAX_EXITS];
} nj_jit_block;

typedef struct nj_jit_entry {
    const nj_method *method;
    /* Only mapped methods compile; their code_len fits in 16 bits. */
    nj_u2 pc;
    /* Slot + 1 within this method bucket, zero at the end. A negative
     * value pins a refused entry even if the probe map is recycled. */
    nj_s2 bucket_next;
    void *code;
#if NJ_JIT_RV32_CHAIN_ACTIVE
    struct nj_jit_entry *link; /* data only, cleared before target retirement */
#endif
    nj_jit_block block;
} nj_jit_entry;

#if NJ_JIT_RV32_CHAIN_ACTIVE
/* Take at most one simple goto in a linked exit. The compiler charges
 * its bytecode only on a successful native hop; C still sees the original
 * exit PC if the link has not been published or admission fails. */
static inline nj_u4 nj_jit_follow_goto(const nj_method *m, nj_u4 pc)
{
    nj_u4 target;
    nj_s4 offset;
    if (pc >= m->code_len || m->code_len - pc < 3u ||
        m->code[pc] != 0xa7u) return pc;
    offset = (nj_s2)(((nj_u2)m->code[pc + 1u] << 8) | m->code[pc + 2u]);
    if (offset < 0) {
        if ((nj_u4)-offset > pc) return pc;
        target = pc - (nj_u4)-offset;
    } else {
        if ((nj_u4)offset >= m->code_len - pc) return pc;
        target = pc + (nj_u4)offset;
    }
    return target;
}

/* Private fourth argument of runtime-emitted RV32 blocks. A tail jump
 * publishes the next entry state here. The final block returns the usual
 * result word relative to that state, including on a guard failure. */
typedef struct nj_jit_chain {
    nj_jit_entry *entry;
    nj_value *sp;
    nj_u4 budget;
    nj_u4 hops;
    nj_value *stack, *limit;
} nj_jit_chain;
typedef nj_u4 (*nj_jit_chain_fn)(nj_value *, nj_value *, nj_u4, nj_jit_chain *);
int nj_rv32_compile_chain(nj_vm *, const nj_method *, nj_u4, nj_u1 *,
                          nj_size, nj_jit_block *);
#endif

/* Native block entry. Arguments are the interpreter's operand stack pointer,
 * the frame locals pointer and the remaining scheduling budget (in Java
 * bytecodes); neither pointer is advanced and no frame slot outside the
 * block's own operand-stack range is touched. The result word is returned in
 * the integer result register (a0/w0). */
typedef nj_u4 (*nj_jit_fn)(nj_value *incoming_sp, nj_value *locals,
                           nj_u4 budget);

#define NJ_JIT_FAULT_BIT 0x80000000u
#define NJ_JIT_FAULT_INDEX_SHIFT 24u
#define NJ_JIT_FAULT_INDEX_MASK 0x7fu
#define NJ_JIT_FAULT_COMPLETED_MASK 0x00ffffffu
#define NJ_JIT_EXIT_SHIFT 4u
#define NJ_JIT_EXIT_INDEX_MASK 0x0fu

/* Portable code generator: usable on any host for encoding tests. Returns 1
 * for a nonempty block, 0 when declined. No writes beyond capacity.
 * `vm` may be NULL on a host without a VM: instance-field and array opcodes are
 * then declined (their operands cannot be resolved), everything else works. */
int nj_rv32_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                    nj_size capacity, nj_jit_block *out);
int nj_arm64_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                     nj_size capacity, nj_jit_block *out);
int nj_x86_64_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                      nj_size capacity, nj_jit_block *out);
int nj_mips32_compile(nj_vm *vm, const nj_method *m, nj_u4 pc, nj_u1 *buf,
                      nj_size capacity, nj_jit_block *out);

/* Scan only: no emission, allocation, resolution or callbacks. size is zero;
 * emission may later shorten the prefix to fit the code buffer. This is the
 * hot-site cost path and must stay allocation-free and callback-free. */
int nj_rv32_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc,
                    nj_jit_block *out);
int nj_arm64_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc,
                     nj_jit_block *out);
int nj_x86_64_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc,
                      nj_jit_block *out);
int nj_mips32_analyze(nj_vm *vm, const nj_method *m, nj_u4 pc,
                      nj_jit_block *out);
void *nj_jit_scratch(nj_vm *vm, nj_size size);

/* Record one runtime-faulting instruction in a block under construction.
 * `start_pc` is the block entry, `fault_pc` the instruction's own pc and
 * `sp_delta` the operand stack depth before that instruction, all relative to
 * the block entry. Returns 1 when recorded, 0 when the block already holds
 * NJ_JIT_MAX_FAULTS faults (the caller must then end the block before this
 * instruction). */
static inline int nj_jit_record_fault(nj_jit_block *block, nj_u4 start_pc,
                                      nj_u4 fault_pc, int sp_delta)
{
    nj_jit_fault *f;
    nj_u4 off;
    if (!block || block->nfaults >= NJ_JIT_MAX_FAULTS || fault_pc < start_pc) {
        return 0;
    }
    off = fault_pc - start_pc;
    if (off > 0xffffu) {
        return 0;
    }
    f = &block->faults[block->nfaults];
    f->pc_off = (nj_u2)off;
    f->sp_delta = (nj_s2)sp_delta;
    block->nfaults++;
    return 1;
}

/* Record one exit in a block under construction. `start_pc` is the block
 * entry, `pc` the bytecode position to resume at and `sp_delta` the operand
 * stack there. The stored PC offset is signed so an unconditional backward
 * branch can leave through the same exit path. Identical exits are shared.
 * exits[0] is reserved for the end of the straight-line window. Returns the
 * exit index, or -1 when the block already holds NJ_JIT_MAX_EXITS exits. */
static inline int nj_jit_record_exit(nj_jit_block *block, nj_u4 start_pc,
                                     nj_u4 pc, int sp_delta)
{
    nj_s4 off;
    nj_u4 i;
    if (!block) return -1;
    off = (nj_s4)pc - (nj_s4)start_pc;
    for (i = 0; i < block->nexits; ++i) {
        if (block->exits[i].pc_off == off &&
            block->exits[i].sp_delta == (nj_s2)sp_delta) {
            return (int)i;
        }
    }
    if (block->nexits >= NJ_JIT_MAX_EXITS) {
        return -1;
    }
    block->exits[block->nexits].pc_off = off;
    block->exits[block->nexits].sp_delta = (nj_s2)sp_delta;
    block->nexits++;
    return (int)block->nexits - 1;
}

#include "nj_bytecode_info.h"

/* Keep the backend interface independent of the shared decoder. */
#define nj_jit_numeric_constant nj_bc_numeric_constant
#define nj_jit_cp_peek          nj_bc_cp_peek
#define nj_jit_instance_field   nj_bc_instance_field
#define nj_jit_static_field     nj_bc_static_field

/* Long and double constants use the same raw big-endian class-file payload
 * as int/float, but eight bytes wide.  Keep the tag check and bounds here so
 * backends can lower ldc2_w without duplicating constant-pool parsing. */
static inline int nj_jit_wide_constant(const nj_method *m, unsigned index,
                                       nj_u8 *bits)
{
    const nj_class *c = m ? m->owner : NULL;
    nj_u4 info, off, tag;
    if (!c || !c->cp_info || !c->data || !bits || index == 0u ||
        index >= c->cp_count) return 0;
    info = c->cp_info[index];
    tag = info & 15u;
    if (tag != NJ_CP_LONG && tag != NJ_CP_DOUBLE) return 0;
#if !NJ_ENABLE_LONG
    return 0;
#endif
#if !NJ_ENABLE_FLOAT
    if (tag == NJ_CP_DOUBLE) return 0;
#endif
    off = info >> 4;
    if (!off || off > c->data_len || c->data_len - off < 8u) return 0;
    *bits = ((nj_u8)c->data[off] << 56) | ((nj_u8)c->data[off + 1u] << 48) |
            ((nj_u8)c->data[off + 2u] << 40) |
            ((nj_u8)c->data[off + 3u] << 32) |
            ((nj_u8)c->data[off + 4u] << 24) |
            ((nj_u8)c->data[off + 5u] << 16) |
            ((nj_u8)c->data[off + 6u] << 8) | c->data[off + 7u];
    return 1;
}

/* Conservative opcode filter: bit 0 admits a candidate; bit 1 marks an
 * opcode that can end a block (including unresolved fields). A byte table
 * keeps both interpreter checks small. Backends still validate operands and
 * supported instructions. False positives are safe; false negatives lose JIT
 * coverage. Keep the exhaustive filter regression in test_jit.c in sync. */
static const nj_u1 nj_jit_op_flags[256] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 00..0f */
    1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 10..1f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, /* 20..2f */
    2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 30..3f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 40..4f */
    2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 50..5f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 60..6f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 70..7f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, /* 80..8f */
    1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 3, 3, 3, 3, /* 90..9f */
    3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, /* a0..af */
    2, 2, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, /* b0..bf */
    2, 2, 2, 2, 3, 2, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, /* c0..cf */
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, /* d0..df */
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, /* e0..ef */
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, /* f0..ff */
};
static inline int nj_jit_opcode_candidate(nj_u1 op)
{
    return nj_jit_op_flags[op] & 1u;
}

static inline int nj_jit_probe_boundary(nj_u1 op)
{
    return nj_jit_op_flags[op] >> 1;
}

typedef struct nj_jit_ticket {
    struct nj_jit_entry *entry;
    nj_u2 *cell;    /* this site's probe-map cell; valid until execute returns */
} nj_jit_ticket;

/* Interpreter and runtime share the live map. Its cells may be moved by
 * compaction or dropped at eviction, so never retain one across probes. */
#define JIT_CODE_SETS (NJ_JIT_CACHE_ENTRIES / NJ_JIT_CACHE_WAYS)
#define JIT_ARENA_CELLS (NJ_JIT_METHOD_ARENA_BYTES / 2u)
#define JIT_METHOD_BUCKETS 256u

#define JIT_CELL_COMPILED 0x8000u
#define JIT_CELL_SLOT_MASK 0x3ffu
#define JIT_CELL_REFUSED 0x4000u

#define JIT_COUNTERS(X) \
    X(executed_blocks) X(linked_blocks) X(bytecodes) X(method_map_evictions) X(faults)
#define JIT_DETAILS(X) \
    X(queries) X(code_hits) X(cold_skips) X(negative_hits) \
    X(probe_only_skips) X(budget_skips) X(stack_skips)

typedef struct nj_jit_method {
    const nj_method *method;
    nj_u4 off;   /* first cell in the arena, or 0xFFFFFFFF when unmapped */
    nj_u2 pcs;   /* method->code_len when mapped */
    nj_u4 usage; /* LRU stamp */
    nj_u2 next;  /* method hash chain; slot index + 1, zero is the end */
} nj_jit_method;

struct nj_jit {
    struct nj_engine base;
    nj_vm *vm;
    nj_jit_stats stats;
    nj_jit_mode mode;
    nj_u4 allocation_backoff;
    /* Hot-path cache: consecutive probes almost always stay in one method, so
     * the map lookup collapses to a pointer compare. Invalidated whenever the
     * arena moves a method's cells. */
    const nj_method *cur_method;
    nj_u2 *cur_map;
    /* Conservative per-method PC filters used only under allocation pressure.
     * Colliding methods/PCs admit extra probes; they must never hide live code. */
    nj_u4 code_methods[JIT_METHOD_BUCKETS];
#if NJ_JIT_STATS
    struct {
#define JIT_U32(name) nj_u4 name;
        JIT_COUNTERS(JIT_U32)
        JIT_DETAILS(JIT_U32)
#undef JIT_U32
        nj_u4 block_lengths[5];
    } pending;
#endif
    nj_jit_entry entries[NJ_JIT_CACHE_ENTRIES];
    nj_jit_method methods[NJ_JIT_METHOD_ENTRIES];
    nj_u2 method_heads[JIT_METHOD_BUCKETS];
    nj_u2 cells[JIT_ARENA_CELLS];
    nj_u1 code_next[JIT_CODE_SETS];
    nj_u4 arena_used;
    nj_u4 usage_tick;
    void *backend_scratch;
    nj_size backend_scratch_size;
    nj_u1 compile_buf[NJ_JIT_MAX_CODE_BYTES];
    /* Separate from method_heads: code can outlive the bytecode map. */
    nj_s2 code_heads[JIT_METHOD_BUCKETS];
};

/* A delegated external engine or probe-only session must see every call. */
static inline int nj_jit_is_executing(const nj_vm *vm)
{
    return vm->jit && vm->engine == &vm->jit->base &&
           vm->jit->mode == NJ_JIT_MODE_EXECUTE;
}

/* The caller has checked vm->jit and the bytecode bounds. Only a refusal in
 * the current method can skip a probe. Backoff must still consume each probe
 * and detailed builds must account for every query and negative hit. */
static inline int nj_jit_site_refused(const nj_vm *vm, const nj_method *m, nj_u4 pc)
{
#if NJ_JIT_STATS && NJ_JIT_DETAILED_STATS
    (void)vm; (void)m; (void)pc;
    return 0;
#else
    const struct nj_jit *jit = vm->jit;
    return jit->cur_method == m && jit->cur_map && !jit->allocation_backoff &&
           jit->cur_map[pc] == JIT_CELL_REFUSED;
#endif
}

#if NJ_JIT_STATS
#  define JIT_COUNT(jit, field, n) ((jit)->pending.field += (n))
#else
#  define JIT_COUNT(jit, field, n) ((void)0)
#endif
#if NJ_JIT_STATS && NJ_JIT_DETAILED_STATS
#  define JIT_DETAIL(jit, field) JIT_COUNT(jit, field, 1u)
#else
#  define JIT_DETAIL(jit, field) ((void)0)
#endif

#if NJ_JIT_HOST_SUPPORTED
static inline int nj_jit_guard(struct nj_jit *jit, const nj_jit_block *b,
                               const nj_frame *fr, nj_value *sp, nj_u4 budget)
{
    (void)jit;
    if (b->insns > budget) {
        JIT_DETAIL(jit, budget_skips);
        return 0;
    }
    if (sp < fr->stack || sp > fr->stack_limit ||
        sp - fr->stack < b->min_stack || fr->stack_limit - sp < b->max_growth) {
        JIT_DETAIL(jit, stack_skips);
        return 0;
    }
    return 1;
}

/* Return -1 for a stale map cell, 0 for a guard/refusal, 1 for a ticket.
 * The map can outlive the code that once occupied this slot. */
static inline int nj_jit_probe_hit(struct nj_jit *jit, const nj_frame *fr, nj_u4 pc,
                                   nj_value *sp, nj_u4 budget, nj_jit_ticket *ticket,
                                   nj_u2 *cell)
{
    nj_u2 v = *cell;
    nj_jit_entry *e = &jit->entries[v & JIT_CELL_SLOT_MASK];
    if (!e->code || e->method != fr->m || e->pc != pc) return -1;
    if (e->bucket_next < 0) {
        *cell = JIT_CELL_REFUSED;
        JIT_DETAIL(jit, negative_hits);
        return 0;
    }
    JIT_DETAIL(jit, code_hits);
    if (jit->mode == NJ_JIT_MODE_PROBE_ONLY) {
        JIT_DETAIL(jit, probe_only_skips);
        return 0;
    }
    if (!nj_jit_guard(jit, &e->block, fr, sp, budget)) return 0;
    ticket->entry = e;
    ticket->cell = cell;
    return 1;
}

int nj_jit_probe_slow(struct nj_jit *jit, const nj_frame *fr,
                      nj_u4 pc, nj_value *sp, nj_u4 budget,
                      nj_jit_ticket *ticket);

/* Called only with a live frame and a pc inside its method. The interpreter
 * checks each native exit before probing again. Reuse its map lookup without
 * revalidating the ticket storage, frame and code bounds on every hit. */
NJ_ALWAYS_INLINE int nj_jit_probe_live(nj_vm *vm, const nj_frame *fr, nj_u4 pc,
                                       nj_value *sp, nj_u4 budget,
                                       nj_jit_ticket *ticket)
{
    struct nj_jit *jit = vm->jit;
    const nj_method *m;
    if (!jit || vm->engine != &jit->base || !budget) return 0;
#if NJ_ENABLE_DEBUG
    if (vm->trace) return 0;
#endif
    JIT_DETAIL(jit, queries);
    m = fr->m;
    /* Reuse the live map itself. No second cache to invalidate on a
     * compaction or eviction. Backoff must still consume every probe. */
    if (m == jit->cur_method && jit->cur_map && !jit->allocation_backoff) {
        nj_u2 *cell = &jit->cur_map[pc];
        nj_u2 v = *cell;
        if (v == JIT_CELL_REFUSED) {
            JIT_DETAIL(jit, negative_hits);
            return 0;
        }
        if (v & JIT_CELL_COMPILED) {
            int hit = nj_jit_probe_hit(jit, fr, pc, sp, budget, ticket, cell);
            if (hit >= 0) return hit;
        }
    }
    return nj_jit_probe_slow(jit, fr, pc, sp, budget, ticket);
}
#endif

/* Frame-local conservative PC mask (bit pc % 32). Refresh on frame changes,
 * quantum resume and failed execution. During allocation backoff it includes
 * every surviving executable entry; otherwise it admits all sites. This is
 * metadata-only, advances bounded backoff, and never calls the port. */
nj_u4 nj_jit_method_probe_mask(nj_vm *vm, const nj_method *m);

/* Probe mutates only bounded JIT metadata; it never touches frame slots, calls
 * the port, allocates, frees or enters Java. Consume the ticket immediately,
 * after SAVE, before another probe or any engine/lifetime change. */
int nj_jit_probe(nj_vm *vm, const nj_frame *fr, nj_u4 pc, nj_value *sp,
                 nj_u4 budget, nj_jit_ticket *ticket);
nj_u4 nj_jit_execute(nj_vm *vm, nj_frame *fr, nj_u4 *pc, nj_value **sp,
                     nj_u4 budget, const nj_jit_ticket *ticket);
#if NJ_JIT_RV32_CHAIN_ACTIVE
nj_u4 nj_jit_execute_chain(nj_vm *vm, nj_frame *fr, nj_u4 *pc, nj_value **sp,
                           nj_u4 budget, const nj_jit_ticket *ticket);
#else
#  define nj_jit_execute_chain nj_jit_execute
#endif
/* Convenience for internal callers that have already published frame state.
 * Returns bytecodes executed, updating pc/sp only on success. */
nj_u4 nj_jit_try_block(nj_vm *vm, nj_frame *fr, nj_u4 *pc,
                       nj_value **sp, nj_u4 budget);
#endif
#endif
