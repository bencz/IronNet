/*
 * IronNet CLR Interpreter
 * ir_front.h - The state of the IronIR front end (ir_check.c), shared with the emitter (ir_emit.c)
 *
 * The front end decodes and validates a method body and computes the stack state at the entry of every reachable
 * block (docs/design/ironir.md, section 3). The emitter walks the blocks in IL order, loads each block's entry state
 * and steps the same simulation instruction by instruction, so the stack kinds it specializes on are the ones the
 * check computed (one implementation of the typing rules of III.1.5).
 */

#ifndef IRON_IR_FRONT_H
#define IRON_IR_FRONT_H

#include "iron/exec.h"
#include "iron/opcodes.h"

/* Kinds of evaluation-stack entries: the CLI's stack types (III.1.5) with float32 kept apart from float64, the null
 * type of ldnull, and value types. K_ANY stands for a type the check cannot classify (a generic parameter left open),
 * which every rule accepts. */
typedef enum ir_kind {
    K_I4 = 1,
    K_I8,
    K_I,
    K_R4,
    K_R8,
    K_O,
    K_NULL,
    K_BYREF,
    K_VT,
    K_ANY
} ir_kind_t;

typedef struct ir_entry {
    iron_u8 kind;
    iron_u8 readonly_pointer;      /* a controlled-mutability managed pointer (III.1.8.1.2.2) */
    iron_runtime_type_t *type;     /* the class of K_O, the element of K_BYREF, the value type of K_VT; NULL when unknown */
} ir_entry_t;

/* Prefix bits of a decoded instruction. */
enum {
    PREFIX_UNALIGNED = 0x01,
    PREFIX_VOLATILE = 0x02,
    PREFIX_TAIL = 0x04,
    PREFIX_CONSTRAINED = 0x08,
    PREFIX_READONLY = 0x10,
    PREFIX_NO = 0x20
};

typedef struct ir_insn {
    iron_u32 offset;               /* first byte, prefixes included: the only valid branch target of the instruction */
    iron_u32 next;                 /* the byte after the instruction */
    iron_opcode_t opcode;
    iron_u8 prefixes;
    iron_u8 no_flags;
    iron_u32 operand;              /* token, local or argument index, branch target offset, switch case count */
    iron_u32 switch_table;         /* offset of the first switch displacement */
    iron_token_t constrained_token;
} ir_insn_t;

typedef struct ir_block {
    iron_u32 first;                /* index of the first instruction */
    iron_u32 last;                 /* index of the last instruction */
    iron_u32 depth;                /* entry stack depth, once has_state */
    ir_entry_t *state;             /* the entry state, depth entries, once has_state */
    iron_bool has_state;
    iron_bool reachable;
    iron_bool simulated;
    iron_bool queued;
} ir_block_t;

/* Offset classes kept per IL byte. */
enum {
    OFFSET_START = 0x01,           /* an instruction (with its prefixes) starts here */
    OFFSET_LEADER = 0x02,          /* a basic block starts here */
    OFFSET_INSIDE_PREFIXED = 0x04  /* the opcode of a prefixed instruction: not a valid target (III.2) */
};

typedef struct ir_checker {
    iron_thread_context_t *thread;
    iron_allocator_t *allocator;
    iron_runtime_method_t *method;
    const iron_method_body_t *body;
    const iron_u8 *code;
    iron_u32 code_size;
    iron_u8 *offset_flags;         /* code_size + 1 entries */
    iron_u32 *offset_insn;         /* instruction index starting at each offset, UINT32_MAX elsewhere */
    ir_insn_t *insns;
    iron_u32 insn_count;
    ir_block_t *blocks;
    iron_u32 block_count;
    iron_u32 *offset_block;        /* block index of each block start offset */
    iron_size state_entries;       /* entries of all block entry states, bounded by IR_FRONT_MAX_STATE_ENTRIES */
    ir_entry_t *stack;             /* the simulated stack */
    iron_u32 depth;
    iron_u32 max_stack;
    iron_u32 *worklist;
    iron_u32 worklist_count;
    iron_u32 arg_count;
    iron_runtime_type_t **arg_types;
    iron_bool this_is_byref;
    iron_bool seeding;             /* propagate sets a handler's entry state, not a transfer of control */
    iron_ir_check_result_t result;
} ir_checker_t;

/* Entries of all block entry states together. A body needing more (thousands of blocks entered with a deep stack) is
 * rejected as invalid, as .NET's JIT rejects bodies past its own limits; it bounds the front end's memory. */
#define IR_FRONT_MAX_STATE_ENTRIES ((iron_size)1 << 20)

/* Runs the front end over method: pushes a frame record for it on thread (the resolvers work in the current frame's
 * generic context, exec_internal.h), decodes, validates and simulates. The result is in checker->result; whatever it
 * is, iron_ir_front_finish must be called, which pops the frame record and frees the state. */
void iron_ir_front_run(ir_checker_t *checker, iron_thread_context_t *thread, iron_runtime_method_t *method, iron_stack_frame_t *frame);
void iron_ir_front_finish(ir_checker_t *checker, iron_stack_frame_t *frame);

/* Loads block's entry state into the simulated stack. */
void iron_ir_front_enter_block(ir_checker_t *checker, const ir_block_t *block);

/* Applies instruction index to the simulated stack, as the check did (no merging into successor blocks). */
iron_bool iron_ir_front_step(ir_checker_t *checker, iron_u32 index);

/* The block starting at offset, which must be a block leader. */
ir_block_t *iron_ir_front_block_at(ir_checker_t *checker, iron_u32 offset);

/* Branch, leave and switch targets of insn: their number, and the IL offset of target index. */
iron_u32 iron_ir_front_target_count(const ir_insn_t *insn);
iron_bool iron_ir_front_target(ir_checker_t *checker, const ir_insn_t *insn, iron_u32 index, iron_u32 *target);

/* Whether control can continue after an instruction with opcode to the next one. */
iron_bool iron_ir_front_falls_through(iron_opcode_t opcode);

/* The innermost clause (the first in the table, II.19) of a finally or fault handler that is the innermost region
 * around offset (endfinally, I.12.4.2.8.2.6); IRON_FALSE when the innermost region is anything else. */
iron_bool iron_ir_front_finally_clause(const ir_checker_t *checker, iron_u32 offset, iron_u32 *clause_index);

/* The innermost catch or filter clause whose handler encloses offset at any depth (rethrow, I.12.4.2.8.2.2). */
iron_bool iron_ir_front_catch_clause(const ir_checker_t *checker, iron_u32 offset, iron_u32 *clause_index);

/* The kind of an exception clause (IRON_EX_CLAUSE_*) and whether offset lies in its try block, its handler or its
 * filter (II.25.4.6). */
static inline iron_u32 iron_ir_clause_kind(const iron_exception_clause_t *clause)
{
    return clause->flags & (IRON_EX_CLAUSE_FILTER | IRON_EX_CLAUSE_FINALLY | IRON_EX_CLAUSE_FAULT);
}

/* Whether clause is a catch or filter clause, whose hidden local holds the exception its handler handles. */
static inline iron_bool iron_ir_clause_catches(const iron_exception_clause_t *clause)
{
    iron_u32 kind = iron_ir_clause_kind(clause);

    return kind == IRON_EX_CLAUSE_EXCEPTION || kind == IRON_EX_CLAUSE_FILTER;
}

static inline iron_bool iron_ir_in_range(iron_u32 offset, iron_u32 start, iron_u32 length)
{
    return offset >= start && offset - start < length;
}

static inline iron_bool iron_ir_in_try(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return iron_ir_in_range(offset, clause->try_offset, clause->try_length);
}

static inline iron_bool iron_ir_in_handler(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return iron_ir_in_range(offset, clause->handler_offset, clause->handler_length);
}

static inline iron_bool iron_ir_in_filter(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return iron_ir_clause_kind(clause) == IRON_EX_CLAUSE_FILTER &&
           iron_ir_in_range(offset, clause->u.filter_offset, clause->handler_offset - clause->u.filter_offset);
}

/* Whether type is void (a missing return type is void as well). */
static inline iron_bool iron_ir_type_is_void(const iron_runtime_type_t *type)
{
    return !type || type->element_type == IRON_TYPE_VOID || iron_type_is_well_known(type, IRON_WELL_KNOWN_VOID);
}

#endif /* IRON_IR_FRONT_H */
