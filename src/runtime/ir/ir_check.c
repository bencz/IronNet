/*
 * IronNet CLR Interpreter
 * ir_check.c - The front end of the IronIR translator run as a check (docs/design/ironir.md, sections 3 and 6)
 *
 * Decodes a method body once, validates its structure (III.1.7, the exception clauses of I.12.4.2.7 and I.12.4.2.8,
 * the prefixes of III.2), resolves every token in the method's generic context and simulates the evaluation stack over
 * the reachable blocks in IL order (III.1.7.5), merging block entry states (III.1.8.1.3 and section 6.2 of the design)
 * and checking the operand kinds of each instruction against the tables of III.1.5. It produces no code yet.
 */

#include "iron/exec.h"
#include "iron/opcodes.h"
#include "iron/metadata.h"
#include "iron/runtime.h"
#include "iron/debug.h"
#include "../exec_internal.h"
#include "../loader.h"
#include <string.h>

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
    iron_u32 state;                /* index of the entry state in the entry pool */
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
    ir_entry_t *pool;              /* block entry states, max_stack entries each */
    ir_entry_t *stack;             /* the simulated stack */
    iron_u32 depth;
    iron_u32 max_stack;
    iron_u32 *worklist;
    iron_u32 worklist_count;
    iron_u32 arg_count;
    iron_runtime_type_t **arg_types;
    iron_bool this_is_byref;
    iron_ir_check_result_t result;
} ir_checker_t;

static iron_bool fail(ir_checker_t *checker, iron_u32 offset, const char *reason)
{
    if (checker->result.status == IRON_IR_CHECK_OK) {
        checker->result.status = IRON_IR_CHECK_INVALID;
        checker->result.il_offset = offset;
        checker->result.reason = reason;
    }
    return IRON_FALSE;
}

static iron_bool unresolved(ir_checker_t *checker, iron_u32 offset, iron_token_t token, const char *reason)
{
    if (checker->result.status == IRON_IR_CHECK_OK) {
        checker->result.status = IRON_IR_CHECK_UNRESOLVED;
        checker->result.il_offset = offset;
        checker->result.token = token;
        checker->result.reason = reason;
    }
    return IRON_FALSE;
}

static iron_bool out_of_memory(ir_checker_t *checker)
{
    if (checker->result.status == IRON_IR_CHECK_OK) {
        checker->result.status = IRON_IR_CHECK_NO_MEMORY;
        checker->result.reason = "out of memory";
    }
    return IRON_FALSE;
}

static void *allocate_zeroed(ir_checker_t *checker, iron_size count, iron_size size)
{
    void *memory;

    if (count == 0) {
        count = 1;
    }
    if (count > (iron_size)-1 / size) {
        return NULL;
    }
    memory = iron_alloc(checker->allocator, count * size);
    if (memory) {
        memset(memory, 0, count * size);
    }
    return memory;
}

/* The stack kind of a value of type (III.1.8.1.2.1, column "in stack state"; an enum has the kind of its underlying
 * type, which the loader stores as its element type). */
static ir_entry_t entry_of_type(iron_runtime_type_t *type)
{
    ir_entry_t entry;

    memset(&entry, 0, sizeof(entry));
    entry.type = type;
    if (!type) {
        entry.kind = K_ANY;
        return entry;
    }
    switch (type->element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_CHAR:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2:
        case IRON_TYPE_I4:
        case IRON_TYPE_U4:
            entry.kind = K_I4;
            break;
        case IRON_TYPE_I8:
        case IRON_TYPE_U8:
            entry.kind = K_I8;
            break;
        case IRON_TYPE_I:
        case IRON_TYPE_U:
        case IRON_TYPE_PTR:
        case IRON_TYPE_FNPTR:
            entry.kind = K_I;
            break;
        case IRON_TYPE_R4:
            entry.kind = K_R4;
            break;
        case IRON_TYPE_R8:
            entry.kind = K_R8;
            break;
        case IRON_TYPE_BYREF:
            entry.kind = K_BYREF;
            entry.type = type->element;
            break;
        case IRON_TYPE_VALUETYPE:
        case IRON_TYPE_TYPEDBYREF:
            entry.kind = K_VT;
            break;
        case IRON_TYPE_VAR:
        case IRON_TYPE_MVAR:
            entry.kind = K_ANY;
            entry.type = NULL;
            break;
        default:
            entry.kind = type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM ? K_VT
                       : type->kind == IRON_KIND_GENERIC_PARAM ? K_ANY : K_O;
            break;
    }
    return entry;
}

static ir_entry_t entry_of_kind(ir_kind_t kind)
{
    ir_entry_t entry;

    memset(&entry, 0, sizeof(entry));
    entry.kind = (iron_u8)kind;
    return entry;
}

static iron_bool is_integer(iron_u8 kind)
{
    return kind == K_I4 || kind == K_I8 || kind == K_I;
}

static iron_bool is_float(iron_u8 kind)
{
    return kind == K_R4 || kind == K_R8;
}

static iron_bool is_reference(iron_u8 kind)
{
    return kind == K_O || kind == K_NULL;
}

/* Whether a stack entry may be stored into or passed as a location of type (implicit coercion, III.1.6 and Table
 * III.9). Accepted beyond the verifiable cases, as the design's safety policy runs them: native int and int32 into
 * each other's locations, a managed pointer as a native int and back. */
static iron_bool assignable(const ir_entry_t *entry, iron_runtime_type_t *type)
{
    ir_entry_t location;

    if (entry->kind == K_ANY) {
        return IRON_TRUE;
    }
    location = entry_of_type(type);
    switch (location.kind) {
        case K_ANY:
            return IRON_TRUE;
        case K_I4:
            return entry->kind == K_I4 || entry->kind == K_I;
        case K_I8:
            return entry->kind == K_I8;
        case K_I:
            return entry->kind == K_I || entry->kind == K_I4 || entry->kind == K_BYREF;
        case K_R4:
        case K_R8:
            return is_float(entry->kind);
        case K_O:
            return is_reference(entry->kind);
        case K_BYREF:
            return entry->kind == K_BYREF || entry->kind == K_I;
        case K_VT:
            return entry->kind == K_VT && (!entry->type || !type || entry->type == type);
        default:
            return IRON_FALSE;
    }
}


static iron_bool read_operand(ir_checker_t *checker, iron_u32 at, iron_u32 size, iron_u32 *value)
{
    if (at > checker->code_size || size > checker->code_size - at) {
        return fail(checker, at, "truncated instruction");
    }
    if (size == 1) {
        *value = checker->code[at];
    } else if (size == 2) {
        *value = iron_read_u16_le(checker->code + at);
    } else if (size == 4) {
        *value = iron_read_u32_le(checker->code + at);
    } else {
        *value = 0;
    }
    return IRON_TRUE;
}

static iron_bool branch_target(ir_checker_t *checker, iron_u32 from, iron_u32 next, iron_i64 displacement, iron_u32 *target)
{
    iron_i64 value = (iron_i64)next + displacement;

    if (value < 0 || value >= (iron_i64)checker->code_size) {
        return fail(checker, from, "branch target outside the method body");
    }
    *target = (iron_u32)value;
    return IRON_TRUE;
}

/* Which instructions a prefix may precede (III.2.1 to III.2.6). */
static iron_bool prefix_allows(iron_u8 prefix, iron_opcode_t opcode, iron_u8 no_flags)
{
    switch (prefix) {
        case PREFIX_UNALIGNED:
        case PREFIX_VOLATILE:
            switch (opcode) {
                case IRON_CEE_LDIND_I1: case IRON_CEE_LDIND_U1: case IRON_CEE_LDIND_I2: case IRON_CEE_LDIND_U2:
                case IRON_CEE_LDIND_I4: case IRON_CEE_LDIND_U4: case IRON_CEE_LDIND_I8: case IRON_CEE_LDIND_I:
                case IRON_CEE_LDIND_R4: case IRON_CEE_LDIND_R8: case IRON_CEE_LDIND_REF:
                case IRON_CEE_STIND_REF: case IRON_CEE_STIND_I1: case IRON_CEE_STIND_I2: case IRON_CEE_STIND_I4:
                case IRON_CEE_STIND_I8: case IRON_CEE_STIND_R4: case IRON_CEE_STIND_R8: case IRON_CEE_STIND_I:
                case IRON_CEE_LDFLD: case IRON_CEE_STFLD: case IRON_CEE_LDOBJ: case IRON_CEE_STOBJ:
                case IRON_CEE_INITBLK: case IRON_CEE_CPBLK:
                    return IRON_TRUE;
                case IRON_CEE_LDSFLD: case IRON_CEE_STSFLD:
                    return prefix == PREFIX_VOLATILE;
                default:
                    return IRON_FALSE;
            }
        case PREFIX_TAIL:
            return opcode == IRON_CEE_CALL || opcode == IRON_CEE_CALLI || opcode == IRON_CEE_CALLVIRT;
        case PREFIX_CONSTRAINED:
            return opcode == IRON_CEE_CALLVIRT;
        case PREFIX_READONLY:
            return opcode == IRON_CEE_LDELEMA || opcode == IRON_CEE_CALL;
        case PREFIX_NO:
            if ((no_flags & ~0x07u) != 0 || no_flags == 0) {
                return IRON_FALSE;
            }
            switch (opcode) {
                case IRON_CEE_CASTCLASS: case IRON_CEE_UNBOX: case IRON_CEE_UNBOX_ANY: case IRON_CEE_LDELEMA:
                case IRON_CEE_STELEM: case IRON_CEE_STELEM_REF: case IRON_CEE_STELEM_I: case IRON_CEE_STELEM_I1:
                case IRON_CEE_STELEM_I2: case IRON_CEE_STELEM_I4: case IRON_CEE_STELEM_I8: case IRON_CEE_STELEM_R4:
                case IRON_CEE_STELEM_R8: case IRON_CEE_LDELEM: case IRON_CEE_LDELEM_I1: case IRON_CEE_LDELEM_U1:
                case IRON_CEE_LDELEM_I2: case IRON_CEE_LDELEM_U2: case IRON_CEE_LDELEM_I4: case IRON_CEE_LDELEM_U4:
                case IRON_CEE_LDELEM_I8: case IRON_CEE_LDELEM_I: case IRON_CEE_LDELEM_R4: case IRON_CEE_LDELEM_R8:
                case IRON_CEE_LDELEM_REF: case IRON_CEE_LDFLD: case IRON_CEE_STFLD: case IRON_CEE_CALLVIRT:
                case IRON_CEE_LDVIRTFTN:
                    return IRON_TRUE;
                default:
                    return IRON_FALSE;
            }
        default:
            return IRON_FALSE;
    }
}

static iron_u8 prefix_bit(iron_opcode_t opcode)
{
    switch (opcode) {
        case IRON_CEE_UNALIGNED: return PREFIX_UNALIGNED;
        case IRON_CEE_VOLATILE: return PREFIX_VOLATILE;
        case IRON_CEE_TAIL: return PREFIX_TAIL;
        case IRON_CEE_CONSTRAINED: return PREFIX_CONSTRAINED;
        case IRON_CEE_READONLY: return PREFIX_READONLY;
        case IRON_CEE_NO: return PREFIX_NO;
        default: return 0;
    }
}

/* Decodes every instruction (III.1.7.1), folding prefixes into the instruction they precede. */
static iron_bool decode(ir_checker_t *checker)
{
    iron_u32 offset = 0;

    checker->offset_flags = (iron_u8 *)allocate_zeroed(checker, (iron_size)checker->code_size + 1, sizeof(iron_u8));
    checker->offset_insn = (iron_u32 *)allocate_zeroed(checker, (iron_size)checker->code_size + 1, sizeof(iron_u32));
    checker->insns = (ir_insn_t *)allocate_zeroed(checker, checker->code_size, sizeof(ir_insn_t));
    if (!checker->offset_flags || !checker->offset_insn || !checker->insns) {
        return out_of_memory(checker);
    }
    memset(checker->offset_insn, 0xFF, ((iron_size)checker->code_size + 1) * sizeof(iron_u32));

    while (offset < checker->code_size) {
        ir_insn_t *insn = &checker->insns[checker->insn_count];
        iron_u32 at = offset;

        memset(insn, 0, sizeof(*insn));
        insn->offset = offset;
        for (;;) {
            const iron_opcode_info_t *info;
            iron_opcode_t opcode;
            iron_u32 opcode_size;
            iron_u32 operand_size;
            iron_u8 bit;

            if (at >= checker->code_size || (checker->code[at] == 0xFE && checker->code_size - at < 2)) {
                return fail(checker, insn->offset, "truncated instruction");
            }
            opcode = iron_opcode_decode(checker->code + at, &opcode_size);
            info = iron_opcode_info(opcode);
            if (!info || !info->name || info->opcode != opcode) {
                return fail(checker, at, "undefined opcode");
            }
            if (at != insn->offset) {
                checker->offset_flags[at] |= OFFSET_INSIDE_PREFIXED;
            }
            at += opcode_size;
            bit = prefix_bit(opcode);
            if (bit != 0) {
                iron_u32 value = 0;

                if ((insn->prefixes & bit) != 0) {
                    return fail(checker, insn->offset, "repeated prefix");
                }
                insn->prefixes |= bit;
                operand_size = iron_operand_size(info->operand);
                if (!read_operand(checker, at, operand_size, &value)) {
                    return IRON_FALSE;
                }
                if (bit == PREFIX_UNALIGNED && value != 1 && value != 2 && value != 4) {
                    return fail(checker, insn->offset, "unaligned. alignment other than 1, 2 or 4");
                }
                if (bit == PREFIX_NO) {
                    insn->no_flags = (iron_u8)value;
                }
                if (bit == PREFIX_CONSTRAINED) {
                    insn->constrained_token = value;
                }
                at += operand_size;
                continue;
            }
            insn->opcode = opcode;
            if (info->operand == IRON_OP_SWITCH) {
                iron_u32 count;

                if (!read_operand(checker, at, 4, &count)) {
                    return IRON_FALSE;
                }
                at += 4;
                if (count > (checker->code_size - at) / 4) {
                    return fail(checker, insn->offset, "truncated switch table");
                }
                insn->operand = count;
                insn->switch_table = at;
                at += count * 4;
            } else {
                operand_size = iron_operand_size(info->operand);
                if (!read_operand(checker, at, operand_size, &insn->operand)) {
                    return IRON_FALSE;
                }
                at += operand_size;
            }
            break;
        }
        insn->next = at;
        if (insn->prefixes != 0) {
            iron_u8 bit;

            for (bit = PREFIX_UNALIGNED; bit <= PREFIX_NO; bit = (iron_u8)(bit << 1)) {
                if ((insn->prefixes & bit) != 0 && !prefix_allows(bit, insn->opcode, insn->no_flags)) {
                    return fail(checker, insn->offset, "prefix on an instruction it does not apply to");
                }
            }
            if ((insn->prefixes & (PREFIX_UNALIGNED | PREFIX_VOLATILE)) != 0 &&
                (insn->prefixes & ~(PREFIX_UNALIGNED | PREFIX_VOLATILE)) != 0) {
                return fail(checker, insn->offset, "invalid prefix combination");
            }
        }
        checker->offset_flags[insn->offset] |= OFFSET_START;
        checker->offset_insn[insn->offset] = checker->insn_count;
        checker->insn_count++;
        offset = at;
    }
    return IRON_TRUE;
}

static iron_bool valid_target(const ir_checker_t *checker, iron_u32 target)
{
    return target < checker->code_size && (checker->offset_flags[target] & OFFSET_START) != 0;
}

/* Whether offset is a region boundary: an instruction start or the end of the body. */
static iron_bool valid_boundary(const ir_checker_t *checker, iron_u32 offset)
{
    return offset == checker->code_size || valid_target(checker, offset);
}

static iron_bool falls_through(iron_opcode_t opcode)
{
    switch (opcode) {
        case IRON_CEE_BR: case IRON_CEE_BR_S: case IRON_CEE_RET: case IRON_CEE_THROW: case IRON_CEE_RETHROW:
        case IRON_CEE_LEAVE: case IRON_CEE_LEAVE_S: case IRON_CEE_ENDFINALLY: case IRON_CEE_ENDFILTER: case IRON_CEE_JMP:
            return IRON_FALSE;
        default:
            return IRON_TRUE;
    }
}

static iron_bool is_branch(iron_opcode_t opcode)
{
    const iron_opcode_info_t *info = iron_opcode_info(opcode);

    return info && (info->operand == IRON_OP_BRANCH || info->operand == IRON_OP_SHORT_BRANCH);
}

/* The targets of a branch, leave or switch instruction; target_count receives their number. */
static iron_bool instruction_targets(ir_checker_t *checker, const ir_insn_t *insn, iron_u32 index, iron_u32 *target)
{
    const iron_opcode_info_t *info = iron_opcode_info(insn->opcode);
    iron_i64 displacement;

    if (insn->opcode == IRON_CEE_SWITCH) {
        displacement = (iron_i64)iron_read_i32_le(checker->code + insn->switch_table + index * 4);
    } else if (info->operand == IRON_OP_SHORT_BRANCH) {
        displacement = (iron_i8)(iron_u8)insn->operand;
    } else {
        displacement = (iron_i32)insn->operand;
    }
    return branch_target(checker, insn->offset, insn->next, displacement, target);
}

static iron_u32 target_count(const ir_insn_t *insn)
{
    return insn->opcode == IRON_CEE_SWITCH ? insn->operand : is_branch(insn->opcode) ? 1u : 0u;
}


static iron_u32 clause_kind(const iron_exception_clause_t *clause)
{
    return clause->flags & (IRON_EX_CLAUSE_FILTER | IRON_EX_CLAUSE_FINALLY | IRON_EX_CLAUSE_FAULT);
}

static iron_bool in_range(iron_u32 offset, iron_u32 start, iron_u32 length)
{
    return offset >= start && offset - start < length;
}

static iron_bool in_try(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return in_range(offset, clause->try_offset, clause->try_length);
}

static iron_bool in_handler(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return in_range(offset, clause->handler_offset, clause->handler_length);
}

static iron_bool in_filter(const iron_exception_clause_t *clause, iron_u32 offset)
{
    return clause_kind(clause) == IRON_EX_CLAUSE_FILTER && in_range(offset, clause->u.filter_offset, clause->handler_offset - clause->u.filter_offset);
}

static iron_bool region_contains(iron_u32 outer_start, iron_u32 outer_length, iron_u32 start, iron_u32 length)
{
    return start >= outer_start && length <= outer_length && start - outer_start <= outer_length - length;
}

static iron_bool regions_disjoint(iron_u32 a_start, iron_u32 a_length, iron_u32 b_start, iron_u32 b_length)
{
    return a_start >= b_start + b_length || b_start >= a_start + a_length;
}

typedef struct ir_region {
    iron_u32 start;
    iron_u32 length;
    iron_bool filter;
} ir_region_t;

static iron_u32 clause_regions(const iron_exception_clause_t *clause, ir_region_t regions[3])
{
    iron_u32 count = 0;

    regions[count].start = clause->try_offset;
    regions[count].length = clause->try_length;
    regions[count++].filter = IRON_FALSE;
    regions[count].start = clause->handler_offset;
    regions[count].length = clause->handler_length;
    regions[count++].filter = IRON_FALSE;
    if (clause_kind(clause) == IRON_EX_CLAUSE_FILTER) {
        regions[count].start = clause->u.filter_offset;
        regions[count].length = clause->handler_offset - clause->u.filter_offset;
        regions[count++].filter = IRON_TRUE;
    }
    return count;
}

/* Whether all regions of inner lie inside one region of outer that is not a filter (I.12.4.2.7). */
static iron_bool clause_nests_in(const iron_exception_clause_t *inner, const iron_exception_clause_t *outer)
{
    ir_region_t inner_regions[3];
    ir_region_t outer_regions[3];
    iron_u32 inner_count = clause_regions(inner, inner_regions);
    iron_u32 outer_count = clause_regions(outer, outer_regions);
    iron_u32 o;

    for (o = 0; o < outer_count; o++) {
        iron_u32 i;
        iron_bool all = !outer_regions[o].filter;

        for (i = 0; all && i < inner_count; i++) {
            all = region_contains(outer_regions[o].start, outer_regions[o].length, inner_regions[i].start, inner_regions[i].length);
        }
        if (all) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

static iron_bool clauses_valid(ir_checker_t *checker)
{
    const iron_method_body_t *body = checker->body;
    iron_u32 index;

    for (index = 0; index < body->exception_count; index++) {
        const iron_exception_clause_t *clause = &body->exceptions[index];
        iron_u32 kind = clause_kind(clause);
        iron_u32 other;

        if (kind != IRON_EX_CLAUSE_EXCEPTION && kind != IRON_EX_CLAUSE_FILTER && kind != IRON_EX_CLAUSE_FINALLY &&
            kind != IRON_EX_CLAUSE_FAULT) {
            return fail(checker, clause->try_offset, "exception clause of no defined kind");
        }
        if (clause->try_length == 0 || clause->handler_length == 0 ||
            clause->try_offset > checker->code_size || clause->try_length > checker->code_size - clause->try_offset ||
            clause->handler_offset > checker->code_size || clause->handler_length > checker->code_size - clause->handler_offset ||
            !valid_target(checker, clause->try_offset) || !valid_boundary(checker, clause->try_offset + clause->try_length) ||
            !valid_target(checker, clause->handler_offset) || !valid_boundary(checker, clause->handler_offset + clause->handler_length)) {
            return fail(checker, clause->try_offset, "exception clause region not on instruction boundaries");
        }
        if (kind == IRON_EX_CLAUSE_FILTER &&
            (clause->u.filter_offset >= clause->handler_offset || !valid_target(checker, clause->u.filter_offset))) {
            return fail(checker, clause->try_offset, "filter that does not start before its handler");
        }
        {
            ir_region_t regions[3];
            iron_u32 count = clause_regions(clause, regions);
            iron_u32 a;
            iron_u32 b;

            for (a = 0; a < count; a++) {
                for (b = a + 1; b < count; b++) {
                    if (!regions_disjoint(regions[a].start, regions[a].length, regions[b].start, regions[b].length)) {
                        return fail(checker, clause->try_offset, "regions of one exception clause overlap");
                    }
                }
            }
        }
        for (other = 0; other < index; other++) {
            const iron_exception_clause_t *previous = &body->exceptions[other];
            ir_region_t first[3];
            ir_region_t second[3];
            iron_u32 first_count = clause_regions(previous, first);
            iron_u32 second_count = clause_regions(clause, second);
            iron_bool disjoint = IRON_TRUE;
            iron_u32 a;
            iron_u32 b;

            for (a = 0; a < first_count && disjoint; a++) {
                for (b = 0; b < second_count && disjoint; b++) {
                    disjoint = regions_disjoint(first[a].start, first[a].length, second[b].start, second[b].length);
                }
            }
            if (disjoint || clause_nests_in(previous, clause) || clause_nests_in(clause, previous)) {
                continue;
            }
            /* Mutual protection: the same try block, other regions disjoint, catch or filtered handlers only. */
            if (previous->try_offset == clause->try_offset && previous->try_length == clause->try_length &&
                (clause_kind(previous) == IRON_EX_CLAUSE_EXCEPTION || clause_kind(previous) == IRON_EX_CLAUSE_FILTER) &&
                (kind == IRON_EX_CLAUSE_EXCEPTION || kind == IRON_EX_CLAUSE_FILTER)) {
                iron_bool separate = IRON_TRUE;

                for (a = 1; a < first_count && separate; a++) {
                    for (b = 1; b < second_count && separate; b++) {
                        separate = regions_disjoint(first[a].start, first[a].length, second[b].start, second[b].length);
                    }
                }
                if (separate) {
                    continue;
                }
            }
            return fail(checker, clause->try_offset, "exception clauses neither nest nor are disjoint");
        }
    }
    return IRON_TRUE;
}

/* Whether the instruction at offset may transfer control to target with respect to the protected blocks, filters
 * and handlers (I.12.4.2.8.2.7, I.12.4.2.8.2.8). */
static iron_bool transfer_allowed(const ir_checker_t *checker, iron_u32 source, iron_u32 target, iron_bool leave)
{
    const iron_method_body_t *body = checker->body;
    iron_u32 index;

    for (index = 0; index < body->exception_count; index++) {
        const iron_exception_clause_t *clause = &body->exceptions[index];
        iron_u32 kind = clause_kind(clause);

        if (in_filter(clause, source) != in_filter(clause, target)) {
            return IRON_FALSE;
        }
        if (in_handler(clause, target) && !in_handler(clause, source)) {
            return IRON_FALSE;
        }
        if (in_handler(clause, source) && !in_handler(clause, target)) {
            /* Only leave exits a catch or filtered handler; nothing exits a finally or fault handler. */
            if (!leave || kind == IRON_EX_CLAUSE_FINALLY || kind == IRON_EX_CLAUSE_FAULT) {
                return IRON_FALSE;
            }
        }
        if (in_try(clause, target) && !in_try(clause, source) && target != clause->try_offset) {
            return IRON_FALSE;
        }
        if (in_try(clause, source) && !in_try(clause, target) && !leave) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static iron_bool in_any_region(const ir_checker_t *checker, iron_u32 offset)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];

        if (in_try(clause, offset) || in_handler(clause, offset) || in_filter(clause, offset)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* The innermost region around offset is a finally or fault handler (endfinally, I.12.4.2.8.2.6). */
static iron_bool in_finally_or_fault(const ir_checker_t *checker, iron_u32 offset)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];

        if (in_try(clause, offset) || in_filter(clause, offset) ||
            (in_handler(clause, offset) && clause_kind(clause) != IRON_EX_CLAUSE_FINALLY && clause_kind(clause) != IRON_EX_CLAUSE_FAULT)) {
            return IRON_FALSE;
        }
        if (in_handler(clause, offset)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* rethrow is enclosed in a catch or filtered handler, at any depth (I.12.4.2.8.2.2). */
static iron_bool in_catch(const ir_checker_t *checker, iron_u32 offset)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];
        iron_u32 kind = clause_kind(clause);

        if ((kind == IRON_EX_CLAUSE_EXCEPTION || kind == IRON_EX_CLAUSE_FILTER) && in_handler(clause, offset)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

static iron_bool in_handler_or_filter(const ir_checker_t *checker, iron_u32 offset)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];

        if (in_handler(clause, offset) || in_filter(clause, offset)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Lexical control-flow rules of each instruction (III.1.7, I.12.4.2.8). */
static iron_bool structure_valid(ir_checker_t *checker)
{
    iron_u32 i;

    for (i = 0; i < checker->insn_count; i++) {
        const ir_insn_t *insn = &checker->insns[i];
        iron_u32 count = target_count(insn);
        iron_u32 t;
        iron_bool leave = insn->opcode == IRON_CEE_LEAVE || insn->opcode == IRON_CEE_LEAVE_S;

        for (t = 0; t < count; t++) {
            iron_u32 target;

            if (!instruction_targets(checker, insn, t, &target)) {
                return IRON_FALSE;
            }
            if (!valid_target(checker, target)) {
                return fail(checker, insn->offset, "branch target inside an instruction");
            }
            if (!transfer_allowed(checker, insn->offset, target, leave)) {
                return fail(checker, insn->offset, "branch into or out of a protected block, filter or handler");
            }
        }
        switch (insn->opcode) {
            case IRON_CEE_RET:
            case IRON_CEE_JMP:
                if (in_any_region(checker, insn->offset)) {
                    return fail(checker, insn->offset, "ret or jmp inside a protected block, filter or handler");
                }
                break;
            case IRON_CEE_ENDFINALLY:
                if (!in_finally_or_fault(checker, insn->offset)) {
                    return fail(checker, insn->offset, "endfinally outside a finally or fault handler");
                }
                break;
            case IRON_CEE_RETHROW:
                if (!in_catch(checker, insn->offset)) {
                    return fail(checker, insn->offset, "rethrow outside a catch handler");
                }
                break;
            case IRON_CEE_LOCALLOC:
                if (in_handler_or_filter(checker, insn->offset)) {
                    return fail(checker, insn->offset, "localloc inside a filter or handler");
                }
                break;
            case IRON_CEE_ENDFILTER:
                {
                    iron_u32 index;
                    iron_bool last = IRON_FALSE;

                    for (index = 0; index < checker->body->exception_count; index++) {
                        const iron_exception_clause_t *clause = &checker->body->exceptions[index];

                        if (clause_kind(clause) == IRON_EX_CLAUSE_FILTER && insn->next == clause->handler_offset &&
                            in_filter(clause, insn->offset)) {
                            last = IRON_TRUE;
                        }
                    }
                    if (!last) {
                        return fail(checker, insn->offset, "endfilter that is not the last instruction of a filter");
                    }
                }
                break;
            default:
                break;
        }
        if ((insn->prefixes & PREFIX_TAIL) != 0 &&
            (i + 1 >= checker->insn_count || checker->insns[i + 1].opcode != IRON_CEE_RET || checker->insns[i + 1].prefixes != 0)) {
            return fail(checker, insn->offset, "tail. call not followed by ret");
        }
    }

    /* Fall-through into a handler or filter, or out of a protected block, filter or handler (I.12.4.2.8.1). */
    for (i = 0; i < checker->body->exception_count; i++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[i];
        iron_u32 starts[2];
        iron_u32 ends[3];
        iron_u32 s;
        iron_u32 start_count = 0;
        iron_u32 end_count = 0;

        starts[start_count++] = clause->handler_offset;
        if (clause_kind(clause) == IRON_EX_CLAUSE_FILTER) {
            starts[start_count++] = clause->u.filter_offset;
        }
        ends[end_count++] = clause->try_offset + clause->try_length;
        ends[end_count++] = clause->handler_offset + clause->handler_length;
        if (clause_kind(clause) == IRON_EX_CLAUSE_FILTER) {
            ends[end_count++] = clause->handler_offset;
        }
        for (s = 0; s < start_count; s++) {
            iron_u32 previous;

            if (starts[s] == 0) {
                return fail(checker, starts[s], "a method that starts with a handler or filter");
            }
            for (previous = starts[s] - 1; previous > 0 && (checker->offset_flags[previous] & OFFSET_START) == 0; previous--) {
            }
            if (falls_through(checker->insns[checker->offset_insn[previous]].opcode)) {
                return fail(checker, starts[s], "fall-through into a handler or filter");
            }
        }
        for (s = 0; s < end_count; s++) {
            iron_u32 previous;

            if (ends[s] == 0) {
                continue;
            }
            for (previous = ends[s] - 1; previous > 0 && (checker->offset_flags[previous] & OFFSET_START) == 0; previous--) {
            }
            if (s == end_count - 1 && clause_kind(clause) == IRON_EX_CLAUSE_FILTER) {
                continue;
            }
            if (falls_through(checker->insns[checker->offset_insn[previous]].opcode)) {
                return fail(checker, previous, "fall-through out of a protected block or handler");
            }
        }
    }
    return IRON_TRUE;
}


static iron_bool build_blocks(ir_checker_t *checker)
{
    iron_u32 i;
    iron_u32 block = 0;

    checker->offset_flags[0] |= OFFSET_LEADER;
    for (i = 0; i < checker->insn_count; i++) {
        const ir_insn_t *insn = &checker->insns[i];
        iron_u32 count = target_count(insn);
        iron_u32 t;

        for (t = 0; t < count; t++) {
            iron_u32 target;

            if (!instruction_targets(checker, insn, t, &target)) {
                return IRON_FALSE;
            }
            checker->offset_flags[target] |= OFFSET_LEADER;
        }
        if ((count != 0 || !falls_through(insn->opcode)) && insn->next < checker->code_size) {
            checker->offset_flags[insn->next] |= OFFSET_LEADER;
        }
    }
    for (i = 0; i < checker->body->exception_count; i++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[i];

        checker->offset_flags[clause->try_offset] |= OFFSET_LEADER;
        checker->offset_flags[clause->handler_offset] |= OFFSET_LEADER;
        if (clause->try_offset + clause->try_length < checker->code_size) {
            checker->offset_flags[clause->try_offset + clause->try_length] |= OFFSET_LEADER;
        }
        if (clause->handler_offset + clause->handler_length < checker->code_size) {
            checker->offset_flags[clause->handler_offset + clause->handler_length] |= OFFSET_LEADER;
        }
        if (clause_kind(clause) == IRON_EX_CLAUSE_FILTER) {
            checker->offset_flags[clause->u.filter_offset] |= OFFSET_LEADER;
        }
    }

    for (i = 0; i < checker->insn_count; i++) {
        if ((checker->offset_flags[checker->insns[i].offset] & OFFSET_LEADER) != 0) {
            checker->block_count++;
        }
    }
    checker->blocks = (ir_block_t *)allocate_zeroed(checker, checker->block_count, sizeof(ir_block_t));
    checker->offset_block = (iron_u32 *)allocate_zeroed(checker, (iron_size)checker->code_size + 1, sizeof(iron_u32));
    checker->worklist = (iron_u32 *)allocate_zeroed(checker, checker->block_count, sizeof(iron_u32));
    checker->pool = (ir_entry_t *)allocate_zeroed(checker, (iron_size)checker->block_count * (checker->max_stack + 1u), sizeof(ir_entry_t));
    checker->stack = (ir_entry_t *)allocate_zeroed(checker, (iron_size)checker->max_stack + 1u, sizeof(ir_entry_t));
    if (!checker->blocks || !checker->offset_block || !checker->worklist || !checker->pool || !checker->stack) {
        return out_of_memory(checker);
    }
    for (i = 0; i < checker->insn_count; i++) {
        if ((checker->offset_flags[checker->insns[i].offset] & OFFSET_LEADER) != 0) {
            if (block != 0 || i != 0) {
                if (i != 0) {
                    checker->blocks[block - 1].last = i - 1;
                }
            }
            checker->blocks[block].first = i;
            checker->blocks[block].state = block * (checker->max_stack + 1u);
            checker->offset_block[checker->insns[i].offset] = block;
            block++;
        }
    }
    if (block != 0) {
        checker->blocks[block - 1].last = checker->insn_count - 1;
    }
    return IRON_TRUE;
}

static ir_block_t *block_at(ir_checker_t *checker, iron_u32 offset)
{
    return &checker->blocks[checker->offset_block[offset]];
}


static iron_bool merge_entries(ir_entry_t *stored, const ir_entry_t *incoming, iron_bool *changed)
{
    ir_entry_t merged = *stored;

    if (stored->kind == incoming->kind) {
        if (stored->type != incoming->type) {
            if (stored->kind == K_VT && stored->type && incoming->type) {
                return IRON_FALSE;
            }
            merged.type = stored->kind == K_VT && !stored->type ? incoming->type : NULL;
        }
        merged.readonly_pointer = (iron_u8)(stored->readonly_pointer | incoming->readonly_pointer);
    } else if (stored->kind == K_ANY || incoming->kind == K_ANY) {
        merged = stored->kind == K_ANY ? *stored : *incoming;
        merged.kind = K_ANY;
    } else if (is_reference(stored->kind) && is_reference(incoming->kind)) {
        merged.kind = K_O;
        merged.type = stored->kind == K_NULL ? incoming->type : incoming->kind == K_NULL ? stored->type : NULL;
    } else if ((stored->kind == K_I4 && incoming->kind == K_I) || (stored->kind == K_I && incoming->kind == K_I4)) {
        /* The .NET JIT accepts this merge and widens the int32 value (design, section 6.2). */
        merged.kind = K_I;
        merged.type = NULL;
    } else if (is_float(stored->kind) && is_float(incoming->kind)) {
        merged.kind = K_R8;
        merged.type = NULL;
    } else {
        return IRON_FALSE;
    }
    if (memcmp(&merged, stored, sizeof(merged)) != 0) {
        *stored = merged;
        *changed = IRON_TRUE;
    }
    return IRON_TRUE;
}

static void enqueue(ir_checker_t *checker, ir_block_t *block)
{
    if (!block->queued) {
        block->queued = IRON_TRUE;
        checker->worklist[checker->worklist_count++] = (iron_u32)(block - checker->blocks);
    }
}

/* Merges the current stack into the entry state of the block at target (III.1.8.1.3). */
static iron_bool propagate(ir_checker_t *checker, iron_u32 source, iron_u32 target)
{
    ir_block_t *block = block_at(checker, target);
    ir_entry_t *state = &checker->pool[block->state];
    iron_bool changed = IRON_FALSE;
    iron_u32 i;

    if (!block->has_state) {
        block->has_state = IRON_TRUE;
        block->depth = checker->depth;
        memcpy(state, checker->stack, (iron_size)checker->depth * sizeof(ir_entry_t));
        block->reachable = IRON_TRUE;
        enqueue(checker, block);
        return IRON_TRUE;
    }
    if (block->depth != checker->depth) {
        return fail(checker, source, "stack depths differ where control flow joins");
    }
    block->reachable = IRON_TRUE;
    for (i = 0; i < checker->depth; i++) {
        if (!merge_entries(&state[i], &checker->stack[i], &changed)) {
            return fail(checker, source, "stack entries of different kinds where control flow joins");
        }
    }
    if (changed && block->simulated) {
        enqueue(checker, block);
    }
    return IRON_TRUE;
}


static iron_bool push(ir_checker_t *checker, const ir_insn_t *insn, ir_entry_t entry)
{
    if (checker->depth >= checker->max_stack) {
        return fail(checker, insn->offset, "evaluation stack deeper than max_stack");
    }
    checker->stack[checker->depth++] = entry;
    return IRON_TRUE;
}

static iron_bool push_kind(ir_checker_t *checker, const ir_insn_t *insn, ir_kind_t kind)
{
    return push(checker, insn, entry_of_kind(kind));
}

static iron_bool pop(ir_checker_t *checker, const ir_insn_t *insn, ir_entry_t *entry)
{
    if (checker->depth == 0) {
        return fail(checker, insn->offset, "evaluation stack underflow");
    }
    *entry = checker->stack[--checker->depth];
    return IRON_TRUE;
}

static iron_runtime_type_t *resolve_type(ir_checker_t *checker, const ir_insn_t *insn, iron_token_t token)
{
    iron_runtime_type_t *type = iron_exec_resolve_type_token(checker->thread, token);

    if (!type) {
        unresolved(checker, insn->offset, token, "type token does not resolve");
    }
    return type;
}

static iron_bool is_address(const ir_entry_t *entry)
{
    return entry->kind == K_BYREF || entry->kind == K_I || entry->kind == K_ANY;
}

/* Binary numeric operations (Tables III.2, III.5 and III.7); integer_only for III.5, pointer_rule 1 for add (and
 * add.ovf.un), 2 for sub (and sub.ovf.un). */
static iron_bool binary(ir_checker_t *checker, const ir_insn_t *insn, iron_bool integer_only, int pointer_rule)
{
    ir_entry_t left;
    ir_entry_t right;
    ir_kind_t result;

    if (!pop(checker, insn, &right) || !pop(checker, insn, &left)) {
        return IRON_FALSE;
    }
    if (left.kind == K_ANY || right.kind == K_ANY) {
        return push_kind(checker, insn, K_ANY);
    }
    if (left.kind == right.kind && (left.kind == K_I4 || left.kind == K_I8 || left.kind == K_I)) {
        result = (ir_kind_t)left.kind;
    } else if ((left.kind == K_I4 && right.kind == K_I) || (left.kind == K_I && right.kind == K_I4)) {
        result = K_I;
    } else if (!integer_only && is_float(left.kind) && is_float(right.kind)) {
        result = left.kind == K_R4 && right.kind == K_R4 ? K_R4 : K_R8;
    } else if (pointer_rule == 1 && left.kind == K_BYREF && (right.kind == K_I4 || right.kind == K_I)) {
        result = K_BYREF;
    } else if (pointer_rule == 1 && right.kind == K_BYREF && (left.kind == K_I4 || left.kind == K_I)) {
        result = K_BYREF;
    } else if (pointer_rule == 2 && left.kind == K_BYREF && (right.kind == K_I4 || right.kind == K_I)) {
        result = K_BYREF;
    } else if (pointer_rule == 2 && left.kind == K_BYREF && right.kind == K_BYREF) {
        result = K_I;
    } else {
        return fail(checker, insn->offset, "operand kinds outside the binary operation tables of III.1.5");
    }
    return push_kind(checker, insn, result);
}

/* Comparisons and conditional branches (Table III.4). */
static iron_bool comparable(const ir_entry_t *left, const ir_entry_t *right, iron_bool equality)
{
    if (left->kind == K_ANY || right->kind == K_ANY) {
        return IRON_TRUE;
    }
    if (is_integer(left->kind) && is_integer(right->kind)) {
        return left->kind == right->kind || (left->kind != K_I8 && right->kind != K_I8);
    }
    if (is_float(left->kind) && is_float(right->kind)) {
        return IRON_TRUE;
    }
    if (left->kind == K_BYREF && right->kind == K_BYREF) {
        return IRON_TRUE;
    }
    if ((left->kind == K_BYREF && right->kind == K_I) || (left->kind == K_I && right->kind == K_BYREF)) {
        return equality;
    }
    if (is_reference(left->kind) && is_reference(right->kind)) {
        return equality;
    }
    return IRON_FALSE;
}

static iron_bool compare(ir_checker_t *checker, const ir_insn_t *insn, iron_bool equality, iron_bool push_result)
{
    ir_entry_t left;
    ir_entry_t right;

    if (!pop(checker, insn, &right) || !pop(checker, insn, &left)) {
        return IRON_FALSE;
    }
    if (!comparable(&left, &right, equality)) {
        return fail(checker, insn->offset, "operand kinds outside the comparison table of III.1.5");
    }
    return !push_result || push_kind(checker, insn, K_I4);
}

/* Conversions (Table III.8): numbers convert to anything; a managed pointer or an object only to 64-bit or native
 * integers ("stop GC tracking"). */
static iron_bool convert(ir_checker_t *checker, const ir_insn_t *insn, ir_kind_t result, iron_bool wide_integer)
{
    ir_entry_t value;

    if (!pop(checker, insn, &value)) {
        return IRON_FALSE;
    }
    if (!is_integer(value.kind) && !is_float(value.kind) && value.kind != K_ANY &&
        !(wide_integer && (value.kind == K_BYREF || is_reference(value.kind)))) {
        return fail(checker, insn->offset, "conversion of an operand that is not a number");
    }
    return push_kind(checker, insn, result);
}

static iron_bool pop_address(ir_checker_t *checker, const ir_insn_t *insn)
{
    ir_entry_t address;

    if (!pop(checker, insn, &address)) {
        return IRON_FALSE;
    }
    if (!is_address(&address)) {
        return fail(checker, insn->offset, "indirect access through a value that is not an address");
    }
    return IRON_TRUE;
}

static iron_bool pop_index(ir_checker_t *checker, const ir_insn_t *insn)
{
    ir_entry_t index;

    if (!pop(checker, insn, &index)) {
        return IRON_FALSE;
    }
    if (index.kind != K_I4 && index.kind != K_I && index.kind != K_ANY) {
        return fail(checker, insn->offset, "array index or length that is not int32 or native int");
    }
    return IRON_TRUE;
}

static iron_bool pop_object(ir_checker_t *checker, const ir_insn_t *insn)
{
    ir_entry_t object;

    if (!pop(checker, insn, &object)) {
        return IRON_FALSE;
    }
    if (!is_reference(object.kind) && object.kind != K_ANY) {
        return fail(checker, insn->offset, "object reference expected");
    }
    return IRON_TRUE;
}

static iron_bool pop_assignable(ir_checker_t *checker, const ir_insn_t *insn, iron_runtime_type_t *type)
{
    ir_entry_t value;

    if (!pop(checker, insn, &value)) {
        return IRON_FALSE;
    }
    if (!assignable(&value, type)) {
        return fail(checker, insn->offset, "value of a kind the location does not accept");
    }
    return IRON_TRUE;
}

static iron_bool pop_kind(ir_checker_t *checker, const ir_insn_t *insn, ir_kind_t kind)
{
    ir_entry_t value;

    if (!pop(checker, insn, &value)) {
        return IRON_FALSE;
    }
    if (value.kind == K_ANY || value.kind == kind || (kind == K_I4 && value.kind == K_I) || (kind == K_I && value.kind == K_I4) ||
        (is_float(kind) && is_float(value.kind)) || (kind == K_O && value.kind == K_NULL) ||
        (kind == K_I && value.kind == K_BYREF)) {
        return IRON_TRUE;
    }
    return fail(checker, insn->offset, "value of a kind the instruction does not accept");
}

static iron_bool load_locals(ir_checker_t *checker)
{
    iron_runtime_method_t *method = checker->method;
    iron_assembly_t *assembly = method->declaring_type && method->declaring_type->module ? method->declaring_type->module->assembly : NULL;

    if (checker->body->local_var_sig_token != 0 && !method->locals &&
        !IRON_RESULT_OK(iron_method_load_locals(assembly, method))) {
        return unresolved(checker, 0, checker->body->local_var_sig_token, "local variable signature does not resolve");
    }
    return IRON_TRUE;
}

static iron_runtime_type_t *local_type(ir_checker_t *checker, const ir_insn_t *insn, iron_u32 index, iron_bool *ok)
{
    if (index >= checker->method->local_count || !checker->method->locals) {
        *ok = fail(checker, insn->offset, "local variable index out of range");
        return NULL;
    }
    *ok = IRON_TRUE;
    return checker->method->locals[index];
}

static iron_bool argument_entry(ir_checker_t *checker, const ir_insn_t *insn, iron_u32 index, ir_entry_t *entry, iron_runtime_type_t **type)
{
    if (index >= checker->arg_count) {
        return fail(checker, insn->offset, "argument index out of range");
    }
    *type = checker->arg_types[index];
    if (index == 0 && checker->this_is_byref) {
        memset(entry, 0, sizeof(*entry));
        entry->kind = K_BYREF;
        entry->type = checker->arg_types[0];
        *type = NULL;
    } else {
        *entry = entry_of_type(*type);
    }
    return IRON_TRUE;
}

/* Pops the arguments of a call of method (this included unless newobj), checking each against its parameter. */
static iron_bool pop_call_arguments(ir_checker_t *checker, const ir_insn_t *insn, iron_runtime_method_t *method, iron_bool newobj)
{
    iron_u32 index;

    if (!IRON_RESULT_OK(iron_method_load_signature(method))) {
        return unresolved(checker, insn->offset, insn->operand, "method signature does not resolve");
    }
    for (index = method->param_count; index > 0; index--) {
        iron_runtime_param_t *param = method->params ? method->params[index - 1] : NULL;

        if (!pop_assignable(checker, insn, param ? param->param_type : NULL)) {
            return IRON_FALSE;
        }
    }
    if (!newobj && (method->attrs & IRON_METHOD_STATIC) == 0) {
        ir_entry_t receiver;

        if (!pop(checker, insn, &receiver)) {
            return IRON_FALSE;
        }
        if (receiver.kind != K_ANY && !is_reference(receiver.kind) && receiver.kind != K_BYREF && receiver.kind != K_I &&
            !(receiver.kind == K_VT && (insn->prefixes & PREFIX_CONSTRAINED) != 0)) {
            return fail(checker, insn->offset, "receiver that is neither an object nor an address");
        }
    }
    return IRON_TRUE;
}

static iron_bool push_return(ir_checker_t *checker, const ir_insn_t *insn, iron_runtime_type_t *return_type)
{
    if (!return_type || return_type->element_type == IRON_TYPE_VOID || iron_type_is_well_known(return_type, IRON_WELL_KNOWN_VOID)) {
        return IRON_TRUE;
    }
    return push(checker, insn, entry_of_type(return_type));
}

/* A method signature decoded from a blob of the method's assembly, in its generic context (II.23.2.1-3). */
typedef struct ir_call_signature {
    iron_call_conv_t convention;
    iron_u32 param_count;
    iron_runtime_type_t **param_types;
    iron_runtime_type_t *return_type;
} ir_call_signature_t;

static void free_call_signature(ir_checker_t *checker, ir_call_signature_t *signature)
{
    if (signature->param_types) {
        iron_free(checker->allocator, signature->param_types, (signature->param_count ? signature->param_count : 1u) * sizeof(iron_runtime_type_t *));
        signature->param_types = NULL;
    }
}

static iron_bool decode_call_signature(ir_checker_t *checker, const ir_insn_t *insn, iron_token_t token, iron_u32 blob,
                                       ir_call_signature_t *signature)
{
    iron_assembly_t *assembly = checker->method->declaring_type->module->assembly;
    const iron_u8 *data = NULL;
    iron_u32 size = 0;
    iron_sig_reader_t reader;
    iron_u32 generic_count;
    iron_u32 index;

    memset(signature, 0, sizeof(*signature));
    if (!IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, blob, &data, &size))) {
        return unresolved(checker, insn->offset, token, "call signature blob does not resolve");
    }
    iron_sig_init(&reader, data, size);
    if (!IRON_RESULT_OK(iron_sig_read_method_header(&reader, &signature->convention, &generic_count, &signature->param_count)) ||
        signature->param_count > checker->max_stack) {
        signature->param_count = 0;
        return unresolved(checker, insn->offset, token, "call signature does not decode");
    }
    signature->return_type = iron_exec_resolve_signature_type(checker->thread, &reader);
    signature->param_types = (iron_runtime_type_t **)allocate_zeroed(checker, signature->param_count, sizeof(iron_runtime_type_t *));
    if (!signature->param_types) {
        return out_of_memory(checker);
    }
    for (index = 0; index < signature->param_count; index++) {
        signature->param_types[index] = iron_exec_resolve_signature_type(checker->thread, &reader);
        if (!signature->param_types[index]) {
            break;
        }
    }
    if (!signature->return_type || index != signature->param_count) {
        free_call_signature(checker, signature);
        return unresolved(checker, insn->offset, token, "call signature types do not resolve");
    }
    return IRON_TRUE;
}

/* Pops the arguments a call with signature passes; the receiver too when pop_this. */
static iron_bool pop_signature_arguments(ir_checker_t *checker, const ir_insn_t *insn, const ir_call_signature_t *signature,
                                         iron_bool pop_this)
{
    iron_u32 index;
    ir_entry_t receiver;

    for (index = signature->param_count; index > 0; index--) {
        if (!pop_assignable(checker, insn, signature->param_types[index - 1])) {
            return IRON_FALSE;
        }
    }
    return !pop_this || pop(checker, insn, &receiver);
}

static iron_bool check_calli(ir_checker_t *checker, const ir_insn_t *insn)
{
    iron_assembly_t *assembly = checker->method->declaring_type->module->assembly;
    iron_standalone_sig_row_t row;
    ir_call_signature_t signature;
    ir_entry_t function;
    iron_bool ok;

    if (IRON_TOKEN_TABLE(insn->operand) != IRON_TABLE_STANDALONE_SIG ||
        !IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, insn->operand, &row))) {
        return unresolved(checker, insn->offset, insn->operand, "calli signature token does not resolve");
    }
    if (!decode_call_signature(checker, insn, insn->operand, row.signature, &signature)) {
        return IRON_FALSE;
    }
    ok = pop(checker, insn, &function) && (function.kind == K_I || function.kind == K_ANY ||
                                           fail(checker, insn->offset, "calli target that is not a native int"));
    ok = ok && pop_signature_arguments(checker, insn, &signature,
                                       (signature.convention & IRON_CALL_HAS_THIS) != 0 && (signature.convention & IRON_CALL_EXPLICIT_THIS) == 0);
    ok = ok && push_return(checker, insn, signature.return_type);
    free_call_signature(checker, &signature);
    return ok;
}

/* A call of a method the runtime provides without a signature row (the array methods Get, Set, Address and the
 * constructors of multi-dimensional arrays): its MemberRef carries the signature. */
static iron_bool check_member_ref_call(ir_checker_t *checker, const ir_insn_t *insn, iron_bool newobj)
{
    iron_assembly_t *assembly = checker->method->declaring_type->module->assembly;
    iron_member_ref_row_t row;
    ir_call_signature_t signature;
    iron_bool ok;

    if (IRON_TOKEN_TABLE(insn->operand) != IRON_TABLE_MEMBER_REF ||
        !IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, insn->operand, &row))) {
        return unresolved(checker, insn->offset, insn->operand, "method signature does not resolve");
    }
    if (!decode_call_signature(checker, insn, insn->operand, row.signature, &signature)) {
        return IRON_FALSE;
    }
    ok = pop_signature_arguments(checker, insn, &signature, !newobj && (signature.convention & IRON_CALL_HAS_THIS) != 0);
    ok = ok && (newobj ? push_kind(checker, insn, K_O) : push_return(checker, insn, signature.return_type));
    free_call_signature(checker, &signature);
    return ok;
}

static ir_entry_t byref_to(iron_runtime_type_t *type, iron_bool readonly_pointer)
{
    ir_entry_t entry;

    memset(&entry, 0, sizeof(entry));
    entry.kind = K_BYREF;
    entry.type = type;
    entry.readonly_pointer = (iron_u8)readonly_pointer;
    return entry;
}

static iron_bool simulate_insn(ir_checker_t *checker, iron_u32 index)
{
    const ir_insn_t *insn = &checker->insns[index];
    iron_opcode_t op = insn->opcode;
    ir_entry_t a;
    iron_runtime_type_t *type;
    iron_bool ok = IRON_TRUE;

    switch (op) {
        case IRON_CEE_NOP:
        case IRON_CEE_BREAK:
            return IRON_TRUE;

        case IRON_CEE_LDARG_0: case IRON_CEE_LDARG_1: case IRON_CEE_LDARG_2: case IRON_CEE_LDARG_3:
            return argument_entry(checker, insn, (iron_u32)(op - IRON_CEE_LDARG_0), &a, &type) && push(checker, insn, a);
        case IRON_CEE_LDARG_S: case IRON_CEE_LDARG:
            return argument_entry(checker, insn, insn->operand, &a, &type) && push(checker, insn, a);
        case IRON_CEE_LDARGA_S: case IRON_CEE_LDARGA:
            if (!argument_entry(checker, insn, insn->operand, &a, &type)) {
                return IRON_FALSE;
            }
            return push(checker, insn, a.kind == K_BYREF && !type ? entry_of_kind(K_BYREF) : byref_to(type, IRON_FALSE));
        case IRON_CEE_STARG_S: case IRON_CEE_STARG:
            if (!argument_entry(checker, insn, insn->operand, &a, &type)) {
                return IRON_FALSE;
            }
            if (!pop(checker, insn, &a)) {
                return IRON_FALSE;
            }
            return !type || assignable(&a, type) || fail(checker, insn->offset, "value of a kind the argument does not accept");

        case IRON_CEE_LDLOC_0: case IRON_CEE_LDLOC_1: case IRON_CEE_LDLOC_2: case IRON_CEE_LDLOC_3:
            type = local_type(checker, insn, (iron_u32)(op - IRON_CEE_LDLOC_0), &ok);
            return ok && push(checker, insn, entry_of_type(type));
        case IRON_CEE_LDLOC_S: case IRON_CEE_LDLOC:
            type = local_type(checker, insn, insn->operand, &ok);
            return ok && push(checker, insn, entry_of_type(type));
        case IRON_CEE_LDLOCA_S: case IRON_CEE_LDLOCA:
            type = local_type(checker, insn, insn->operand, &ok);
            return ok && push(checker, insn, byref_to(type, IRON_FALSE));
        case IRON_CEE_STLOC_0: case IRON_CEE_STLOC_1: case IRON_CEE_STLOC_2: case IRON_CEE_STLOC_3:
            type = local_type(checker, insn, (iron_u32)(op - IRON_CEE_STLOC_0), &ok);
            return ok && pop_assignable(checker, insn, type);
        case IRON_CEE_STLOC_S: case IRON_CEE_STLOC:
            type = local_type(checker, insn, insn->operand, &ok);
            return ok && pop_assignable(checker, insn, type);

        case IRON_CEE_LDNULL:
            return push_kind(checker, insn, K_NULL);
        case IRON_CEE_LDC_I4_M1: case IRON_CEE_LDC_I4_0: case IRON_CEE_LDC_I4_1: case IRON_CEE_LDC_I4_2:
        case IRON_CEE_LDC_I4_3: case IRON_CEE_LDC_I4_4: case IRON_CEE_LDC_I4_5: case IRON_CEE_LDC_I4_6:
        case IRON_CEE_LDC_I4_7: case IRON_CEE_LDC_I4_8: case IRON_CEE_LDC_I4_S: case IRON_CEE_LDC_I4:
            return push_kind(checker, insn, K_I4);
        case IRON_CEE_LDC_I8:
            return push_kind(checker, insn, K_I8);
        case IRON_CEE_LDC_R4:
            return push_kind(checker, insn, K_R4);
        case IRON_CEE_LDC_R8:
            return push_kind(checker, insn, K_R8);

        case IRON_CEE_DUP:
            return pop(checker, insn, &a) && push(checker, insn, a) && push(checker, insn, a);
        case IRON_CEE_POP:
            return pop(checker, insn, &a);

        case IRON_CEE_JMP:
            {
                iron_runtime_method_t *target = iron_exec_resolve_method_token(checker->thread, insn->operand);

                if (!target) {
                    return unresolved(checker, insn->offset, insn->operand, "jmp target does not resolve");
                }
                if (checker->depth != 0) {
                    return fail(checker, insn->offset, "jmp with a non-empty evaluation stack");
                }
                if (!IRON_RESULT_OK(iron_method_load_signature(target)) || target->param_count != checker->method->param_count ||
                    (target->attrs & IRON_METHOD_STATIC) != (checker->method->attrs & IRON_METHOD_STATIC)) {
                    return fail(checker, insn->offset, "jmp target signature differs from the current method's");
                }
                return IRON_TRUE;
            }

        case IRON_CEE_CALL:
        case IRON_CEE_CALLVIRT:
        case IRON_CEE_NEWOBJ:
            {
                iron_runtime_method_t *target = iron_exec_resolve_method_token(checker->thread, insn->operand);
                iron_bool newobj = op == IRON_CEE_NEWOBJ;

                if (!target) {
                    return unresolved(checker, insn->offset, insn->operand, "method token does not resolve");
                }
                if ((insn->prefixes & PREFIX_CONSTRAINED) != 0 && !resolve_type(checker, insn, insn->constrained_token)) {
                    return IRON_FALSE;
                }
                if (newobj && (target->attrs & IRON_METHOD_STATIC) != 0) {
                    return fail(checker, insn->offset, "newobj of a static method");
                }
                if (target->declaring_type && target->declaring_type->kind == IRON_KIND_ARRAY && target->is_internal_call &&
                    !target->signature_loaded) {
                    return check_member_ref_call(checker, insn, newobj);
                }
                if (!pop_call_arguments(checker, insn, target, newobj)) {
                    return IRON_FALSE;
                }
                if (newobj) {
                    iron_runtime_type_t *owner = target->declaring_type;
                    ir_entry_t created;

                    if (owner && (owner->kind == IRON_KIND_VALUETYPE || owner->kind == IRON_KIND_ENUM)) {
                        created = entry_of_type(owner);
                    } else {
                        created = entry_of_kind(K_O);
                        created.type = owner;
                    }
                    if (!push(checker, insn, created)) {
                        return IRON_FALSE;
                    }
                } else if (!push_return(checker, insn, target->return_type)) {
                    return IRON_FALSE;
                }
                if ((insn->prefixes & PREFIX_TAIL) != 0 && checker->depth > 1) {
                    return fail(checker, insn->offset, "tail. call with more than its arguments on the stack");
                }
                return IRON_TRUE;
            }
        case IRON_CEE_CALLI:
            return check_calli(checker, insn);

        case IRON_CEE_RET:
            {
                iron_runtime_type_t *return_type = checker->method->return_type;
                iron_bool returns = return_type && return_type->element_type != IRON_TYPE_VOID &&
                                    !iron_type_is_well_known(return_type, IRON_WELL_KNOWN_VOID);

                if (checker->depth != (returns ? 1u : 0u)) {
                    return fail(checker, insn->offset, "ret with the wrong number of values on the stack");
                }
                return !returns || pop_assignable(checker, insn, return_type);
            }

        case IRON_CEE_BR: case IRON_CEE_BR_S:
            return IRON_TRUE;
        case IRON_CEE_BRFALSE: case IRON_CEE_BRFALSE_S: case IRON_CEE_BRTRUE: case IRON_CEE_BRTRUE_S:
            if (!pop(checker, insn, &a)) {
                return IRON_FALSE;
            }
            return a.kind != K_VT || fail(checker, insn->offset, "brtrue or brfalse of a value type");
        case IRON_CEE_BEQ: case IRON_CEE_BEQ_S: case IRON_CEE_BNE_UN: case IRON_CEE_BNE_UN_S:
            return compare(checker, insn, IRON_TRUE, IRON_FALSE);
        case IRON_CEE_BGE: case IRON_CEE_BGE_S: case IRON_CEE_BGT: case IRON_CEE_BGT_S: case IRON_CEE_BLE:
        case IRON_CEE_BLE_S: case IRON_CEE_BLT: case IRON_CEE_BLT_S: case IRON_CEE_BGE_UN: case IRON_CEE_BGE_UN_S:
        case IRON_CEE_BGT_UN: case IRON_CEE_BGT_UN_S: case IRON_CEE_BLE_UN: case IRON_CEE_BLE_UN_S: case IRON_CEE_BLT_UN:
        case IRON_CEE_BLT_UN_S:
            return compare(checker, insn, IRON_FALSE, IRON_FALSE);
        case IRON_CEE_SWITCH:
            return pop_index(checker, insn);
        case IRON_CEE_CEQ:
            return compare(checker, insn, IRON_TRUE, IRON_TRUE);
        case IRON_CEE_CGT_UN:
            {
                ir_entry_t right;
                ir_entry_t left;

                if (!pop(checker, insn, &right) || !pop(checker, insn, &left)) {
                    return IRON_FALSE;
                }
                /* cgt.un also compares object references (Table III.4, note 2). */
                if (!comparable(&left, &right, is_reference(left.kind) && is_reference(right.kind))) {
                    return fail(checker, insn->offset, "operand kinds outside the comparison table of III.1.5");
                }
                return push_kind(checker, insn, K_I4);
            }
        case IRON_CEE_CGT: case IRON_CEE_CLT: case IRON_CEE_CLT_UN:
            return compare(checker, insn, IRON_FALSE, IRON_TRUE);

        case IRON_CEE_ADD:
            return binary(checker, insn, IRON_FALSE, 1);
        case IRON_CEE_SUB:
            return binary(checker, insn, IRON_FALSE, 2);
        case IRON_CEE_MUL: case IRON_CEE_DIV: case IRON_CEE_REM:
            return binary(checker, insn, IRON_FALSE, 0);
        case IRON_CEE_DIV_UN: case IRON_CEE_REM_UN: case IRON_CEE_AND: case IRON_CEE_OR: case IRON_CEE_XOR:
        case IRON_CEE_ADD_OVF: case IRON_CEE_MUL_OVF: case IRON_CEE_MUL_OVF_UN: case IRON_CEE_SUB_OVF:
            return binary(checker, insn, IRON_TRUE, 0);
        case IRON_CEE_ADD_OVF_UN:
            return binary(checker, insn, IRON_TRUE, 1);
        case IRON_CEE_SUB_OVF_UN:
            return binary(checker, insn, IRON_TRUE, 2);
        case IRON_CEE_SHL: case IRON_CEE_SHR: case IRON_CEE_SHR_UN:
            {
                ir_entry_t amount;

                if (!pop(checker, insn, &amount) || !pop(checker, insn, &a)) {
                    return IRON_FALSE;
                }
                if ((amount.kind != K_I4 && amount.kind != K_I && amount.kind != K_ANY) || (!is_integer(a.kind) && a.kind != K_ANY)) {
                    return fail(checker, insn->offset, "operand kinds outside the shift table of III.1.5");
                }
                return push_kind(checker, insn, (ir_kind_t)a.kind);
            }
        case IRON_CEE_NEG:
            if (!pop(checker, insn, &a)) {
                return IRON_FALSE;
            }
            if (!is_integer(a.kind) && !is_float(a.kind) && a.kind != K_ANY) {
                return fail(checker, insn->offset, "neg of an operand that is not a number");
            }
            return push_kind(checker, insn, (ir_kind_t)a.kind);
        case IRON_CEE_NOT:
            if (!pop(checker, insn, &a)) {
                return IRON_FALSE;
            }
            if (!is_integer(a.kind) && a.kind != K_ANY) {
                return fail(checker, insn->offset, "not of an operand that is not an integer");
            }
            return push_kind(checker, insn, (ir_kind_t)a.kind);
        case IRON_CEE_CKFINITE:
            if (!pop(checker, insn, &a)) {
                return IRON_FALSE;
            }
            if (!is_float(a.kind) && a.kind != K_ANY) {
                return fail(checker, insn->offset, "ckfinite of an operand that is not a float");
            }
            return push(checker, insn, a);

        case IRON_CEE_CONV_I1: case IRON_CEE_CONV_I2: case IRON_CEE_CONV_I4: case IRON_CEE_CONV_U1: case IRON_CEE_CONV_U2:
        case IRON_CEE_CONV_U4: case IRON_CEE_CONV_OVF_I1: case IRON_CEE_CONV_OVF_U1: case IRON_CEE_CONV_OVF_I2:
        case IRON_CEE_CONV_OVF_U2: case IRON_CEE_CONV_OVF_I4: case IRON_CEE_CONV_OVF_U4: case IRON_CEE_CONV_OVF_I1_UN:
        case IRON_CEE_CONV_OVF_I2_UN: case IRON_CEE_CONV_OVF_I4_UN: case IRON_CEE_CONV_OVF_U1_UN: case IRON_CEE_CONV_OVF_U2_UN:
        case IRON_CEE_CONV_OVF_U4_UN:
            return convert(checker, insn, K_I4, IRON_FALSE);
        case IRON_CEE_CONV_I8: case IRON_CEE_CONV_U8: case IRON_CEE_CONV_OVF_I8: case IRON_CEE_CONV_OVF_U8:
        case IRON_CEE_CONV_OVF_I8_UN: case IRON_CEE_CONV_OVF_U8_UN:
            return convert(checker, insn, K_I8, IRON_TRUE);
        case IRON_CEE_CONV_I: case IRON_CEE_CONV_U: case IRON_CEE_CONV_OVF_I: case IRON_CEE_CONV_OVF_U:
        case IRON_CEE_CONV_OVF_I_UN: case IRON_CEE_CONV_OVF_U_UN:
            return convert(checker, insn, K_I, IRON_TRUE);
        case IRON_CEE_CONV_R4:
            return convert(checker, insn, K_R4, IRON_FALSE);
        case IRON_CEE_CONV_R8: case IRON_CEE_CONV_R_UN:
            return convert(checker, insn, K_R8, IRON_FALSE);

        case IRON_CEE_LDIND_I1: case IRON_CEE_LDIND_U1: case IRON_CEE_LDIND_I2: case IRON_CEE_LDIND_U2:
        case IRON_CEE_LDIND_I4: case IRON_CEE_LDIND_U4:
            return pop_address(checker, insn) && push_kind(checker, insn, K_I4);
        case IRON_CEE_LDIND_I8:
            return pop_address(checker, insn) && push_kind(checker, insn, K_I8);
        case IRON_CEE_LDIND_I:
            return pop_address(checker, insn) && push_kind(checker, insn, K_I);
        case IRON_CEE_LDIND_R4:
            return pop_address(checker, insn) && push_kind(checker, insn, K_R4);
        case IRON_CEE_LDIND_R8:
            return pop_address(checker, insn) && push_kind(checker, insn, K_R8);
        case IRON_CEE_LDIND_REF:
            return pop_address(checker, insn) && push_kind(checker, insn, K_O);
        case IRON_CEE_STIND_I1: case IRON_CEE_STIND_I2: case IRON_CEE_STIND_I4:
            return pop_kind(checker, insn, K_I4) && pop_address(checker, insn);
        case IRON_CEE_STIND_I8:
            return pop_kind(checker, insn, K_I8) && pop_address(checker, insn);
        case IRON_CEE_STIND_I:
            return pop_kind(checker, insn, K_I) && pop_address(checker, insn);
        case IRON_CEE_STIND_R4: case IRON_CEE_STIND_R8:
            return pop_kind(checker, insn, K_R8) && pop_address(checker, insn);
        case IRON_CEE_STIND_REF:
            return pop_kind(checker, insn, K_O) && pop_address(checker, insn);

        case IRON_CEE_LDOBJ:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_address(checker, insn) && push(checker, insn, entry_of_type(type));
        case IRON_CEE_STOBJ:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_assignable(checker, insn, type) && pop_address(checker, insn);
        case IRON_CEE_CPOBJ:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_address(checker, insn) && pop_address(checker, insn);
        case IRON_CEE_INITOBJ:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_address(checker, insn);
        case IRON_CEE_SIZEOF:
            type = resolve_type(checker, insn, insn->operand);
            return type && push_kind(checker, insn, K_I4);
        case IRON_CEE_LOCALLOC:
            if (!pop_index(checker, insn)) {
                return IRON_FALSE;
            }
            if (checker->depth != 0) {
                return fail(checker, insn->offset, "localloc with more than its size on the stack");
            }
            return push_kind(checker, insn, K_I);
        case IRON_CEE_CPBLK:
            return pop_index(checker, insn) && pop_address(checker, insn) && pop_address(checker, insn);
        case IRON_CEE_INITBLK:
            return pop_index(checker, insn) && pop_kind(checker, insn, K_I4) && pop_address(checker, insn);

        case IRON_CEE_LDSTR:
            {
                iron_assembly_t *assembly = checker->method->declaring_type->module->assembly;
                const iron_u16 *chars;
                iron_u32 length;
                ir_entry_t string;

                if (IRON_TOKEN_TABLE(insn->operand) != 0x70 ||
                    !IRON_RESULT_OK(iron_metadata_get_user_string(&assembly->metadata, insn->operand & 0x00FFFFFFu, &chars, &length))) {
                    return unresolved(checker, insn->offset, insn->operand, "user string token does not resolve");
                }
                string = entry_of_kind(K_O);
                string.type = iron_domain_well_known_type(assembly->domain, IRON_WELL_KNOWN_STRING);
                return push(checker, insn, string);
            }
        case IRON_CEE_LDTOKEN:
            {
                iron_u32 table = IRON_TOKEN_TABLE(insn->operand);
                iron_bool resolved;

                if (table == IRON_TABLE_TYPE_DEF || table == IRON_TABLE_TYPE_REF || table == IRON_TABLE_TYPE_SPEC) {
                    resolved = iron_exec_resolve_type_token(checker->thread, insn->operand) != NULL;
                } else if (table == IRON_TABLE_FIELD) {
                    resolved = iron_exec_resolve_field_token(checker->thread, insn->operand) != NULL;
                } else if (table == IRON_TABLE_METHOD_DEF || table == IRON_TABLE_METHOD_SPEC) {
                    resolved = iron_exec_resolve_method_token(checker->thread, insn->operand) != NULL;
                } else if (table == IRON_TABLE_MEMBER_REF) {
                    resolved = iron_exec_resolve_field_token(checker->thread, insn->operand) != NULL ||
                               iron_exec_resolve_method_token(checker->thread, insn->operand) != NULL;
                } else {
                    resolved = IRON_FALSE;
                }
                if (!resolved) {
                    return unresolved(checker, insn->offset, insn->operand, "ldtoken token does not resolve");
                }
                return push_kind(checker, insn, K_VT);
            }
        case IRON_CEE_ARGLIST:
            return push_kind(checker, insn, K_VT);
        case IRON_CEE_LDFTN:
            return (iron_exec_resolve_method_token(checker->thread, insn->operand) ||
                    unresolved(checker, insn->offset, insn->operand, "method token does not resolve")) &&
                   push_kind(checker, insn, K_I);
        case IRON_CEE_LDVIRTFTN:
            return (iron_exec_resolve_method_token(checker->thread, insn->operand) ||
                    unresolved(checker, insn->offset, insn->operand, "method token does not resolve")) &&
                   pop_object(checker, insn) && push_kind(checker, insn, K_I);

        case IRON_CEE_BOX:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_assignable(checker, insn, type) && push_kind(checker, insn, K_O);
        case IRON_CEE_UNBOX:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_object(checker, insn) && push(checker, insn, byref_to(type, IRON_TRUE));
        case IRON_CEE_UNBOX_ANY:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_object(checker, insn) && push(checker, insn, entry_of_type(type));
        case IRON_CEE_CASTCLASS: case IRON_CEE_ISINST:
            type = resolve_type(checker, insn, insn->operand);
            if (!type || !pop_object(checker, insn)) {
                return IRON_FALSE;
            }
            a = entry_of_kind(K_O);
            a.type = type;
            return push(checker, insn, a);
        case IRON_CEE_THROW:
            return pop_object(checker, insn);
        case IRON_CEE_RETHROW:
            return IRON_TRUE;

        case IRON_CEE_NEWARR:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_index(checker, insn) && push_kind(checker, insn, K_O);
        case IRON_CEE_LDLEN:
            return pop_object(checker, insn) && push_kind(checker, insn, K_I);
        case IRON_CEE_LDELEMA:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_index(checker, insn) && pop_object(checker, insn) &&
                   push(checker, insn, byref_to(type, (insn->prefixes & PREFIX_READONLY) != 0));
        case IRON_CEE_LDELEM_I1: case IRON_CEE_LDELEM_U1: case IRON_CEE_LDELEM_I2: case IRON_CEE_LDELEM_U2:
        case IRON_CEE_LDELEM_I4: case IRON_CEE_LDELEM_U4:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_I4);
        case IRON_CEE_LDELEM_I8:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_I8);
        case IRON_CEE_LDELEM_I:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_I);
        case IRON_CEE_LDELEM_R4:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_R4);
        case IRON_CEE_LDELEM_R8:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_R8);
        case IRON_CEE_LDELEM_REF:
            return pop_index(checker, insn) && pop_object(checker, insn) && push_kind(checker, insn, K_O);
        case IRON_CEE_LDELEM:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_index(checker, insn) && pop_object(checker, insn) && push(checker, insn, entry_of_type(type));
        case IRON_CEE_STELEM_I: case IRON_CEE_STELEM_I1: case IRON_CEE_STELEM_I2: case IRON_CEE_STELEM_I4:
            return pop_kind(checker, insn, op == IRON_CEE_STELEM_I ? K_I : K_I4) && pop_index(checker, insn) && pop_object(checker, insn);
        case IRON_CEE_STELEM_I8:
            return pop_kind(checker, insn, K_I8) && pop_index(checker, insn) && pop_object(checker, insn);
        case IRON_CEE_STELEM_R4: case IRON_CEE_STELEM_R8:
            return pop_kind(checker, insn, K_R8) && pop_index(checker, insn) && pop_object(checker, insn);
        case IRON_CEE_STELEM_REF:
            return pop_kind(checker, insn, K_O) && pop_index(checker, insn) && pop_object(checker, insn);
        case IRON_CEE_STELEM:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_assignable(checker, insn, type) && pop_index(checker, insn) && pop_object(checker, insn);

        case IRON_CEE_LDFLD: case IRON_CEE_LDFLDA: case IRON_CEE_STFLD:
            {
                iron_runtime_field_t *field = iron_exec_resolve_field_token(checker->thread, insn->operand);
                iron_runtime_type_t *field_type;

                if (!field) {
                    return unresolved(checker, insn->offset, insn->operand, "field token does not resolve");
                }
                field_type = iron_field_get_type(field);
                if (op == IRON_CEE_STFLD && !pop_assignable(checker, insn, field_type)) {
                    return IRON_FALSE;
                }
                if (!pop(checker, insn, &a)) {
                    return IRON_FALSE;
                }
                if (a.kind != K_ANY && !is_reference(a.kind) && a.kind != K_BYREF && a.kind != K_I &&
                    !(op == IRON_CEE_LDFLD && a.kind == K_VT)) {
                    return fail(checker, insn->offset, "field access on a value that is neither an object nor an address");
                }
                if (op == IRON_CEE_LDFLD) {
                    return push(checker, insn, entry_of_type(field_type));
                }
                return op == IRON_CEE_STFLD || push(checker, insn, byref_to(field_type, IRON_FALSE));
            }
        case IRON_CEE_LDSFLD: case IRON_CEE_LDSFLDA: case IRON_CEE_STSFLD:
            {
                iron_runtime_field_t *field = iron_exec_resolve_field_token(checker->thread, insn->operand);
                iron_runtime_type_t *field_type;

                if (!field) {
                    return unresolved(checker, insn->offset, insn->operand, "field token does not resolve");
                }
                if ((field->attrs & IRON_FIELD_STATIC) == 0) {
                    return fail(checker, insn->offset, "static field access to an instance field");
                }
                field_type = iron_field_get_type(field);
                if (op == IRON_CEE_STSFLD) {
                    return pop_assignable(checker, insn, field_type);
                }
                return push(checker, insn, op == IRON_CEE_LDSFLD ? entry_of_type(field_type) : byref_to(field_type, IRON_FALSE));
            }

        case IRON_CEE_MKREFANY:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop_address(checker, insn) && push_kind(checker, insn, K_VT);
        case IRON_CEE_REFANYVAL:
            type = resolve_type(checker, insn, insn->operand);
            return type && pop(checker, insn, &a) && push(checker, insn, byref_to(type, IRON_FALSE));
        case IRON_CEE_REFANYTYPE:
            return pop(checker, insn, &a) && push_kind(checker, insn, K_VT);

        case IRON_CEE_LEAVE: case IRON_CEE_LEAVE_S: case IRON_CEE_ENDFINALLY:
            checker->depth = 0;
            return IRON_TRUE;
        case IRON_CEE_ENDFILTER:
            if (!pop_kind(checker, insn, K_I4)) {
                return IRON_FALSE;
            }
            return checker->depth == 0 || fail(checker, insn->offset, "endfilter with more than its result on the stack");

        default:
            return fail(checker, insn->offset, "undefined opcode");
    }
}

static iron_bool simulate_block(ir_checker_t *checker, ir_block_t *block)
{
    iron_u32 i;

    checker->depth = block->depth;
    memcpy(checker->stack, &checker->pool[block->state], (iron_size)block->depth * sizeof(ir_entry_t));
    block->simulated = IRON_TRUE;
    for (i = block->first; i <= block->last; i++) {
        const ir_insn_t *insn = &checker->insns[i];
        iron_u32 count;
        iron_u32 t;

        if (!simulate_insn(checker, i)) {
            return IRON_FALSE;
        }
        count = target_count(insn);
        for (t = 0; t < count; t++) {
            iron_u32 target;

            if (!instruction_targets(checker, insn, t, &target) || !propagate(checker, insn->offset, target)) {
                return IRON_FALSE;
            }
        }
        if (i == block->last && falls_through(insn->opcode)) {
            if (insn->next >= checker->code_size) {
                return fail(checker, insn->offset, "control flows past the end of the method body");
            }
            if (!propagate(checker, insn->offset, insn->next)) {
                return IRON_FALSE;
            }
        }
    }
    return IRON_TRUE;
}

/* Marks the blocks control can reach: from the entry, along branches and fall-through, and into the handlers and
 * filters of clauses whose try block holds a reachable block. Uses the worklist; leaves it empty. */
static iron_bool mark_reachable(ir_checker_t *checker)
{
    iron_bool grew;

    checker->blocks[0].reachable = IRON_TRUE;
    enqueue(checker, &checker->blocks[0]);
    do {
        iron_u32 index;

        while (checker->worklist_count != 0) {
            ir_block_t *block = &checker->blocks[checker->worklist[--checker->worklist_count]];
            const ir_insn_t *last = &checker->insns[block->last];
            iron_u32 count = target_count(last);
            iron_u32 t;

            block->queued = IRON_FALSE;
            for (t = 0; t < count; t++) {
                iron_u32 target;

                if (!instruction_targets(checker, last, t, &target)) {
                    return IRON_FALSE;
                }
                if (!block_at(checker, target)->reachable) {
                    block_at(checker, target)->reachable = IRON_TRUE;
                    enqueue(checker, block_at(checker, target));
                }
            }
            if (falls_through(last->opcode) && last->next < checker->code_size && !block_at(checker, last->next)->reachable) {
                block_at(checker, last->next)->reachable = IRON_TRUE;
                enqueue(checker, block_at(checker, last->next));
            }
        }
        grew = IRON_FALSE;
        for (index = 0; index < checker->body->exception_count; index++) {
            const iron_exception_clause_t *clause = &checker->body->exceptions[index];
            iron_u32 b;
            iron_bool try_reachable = IRON_FALSE;

            for (b = 0; b < checker->block_count && !try_reachable; b++) {
                try_reachable = checker->blocks[b].reachable && in_try(clause, checker->insns[checker->blocks[b].first].offset);
            }
            if (try_reachable && !block_at(checker, clause->handler_offset)->reachable) {
                block_at(checker, clause->handler_offset)->reachable = IRON_TRUE;
                enqueue(checker, block_at(checker, clause->handler_offset));
                grew = IRON_TRUE;
            }
            if (try_reachable && clause_kind(clause) == IRON_EX_CLAUSE_FILTER && !block_at(checker, clause->u.filter_offset)->reachable) {
                block_at(checker, clause->u.filter_offset)->reachable = IRON_TRUE;
                enqueue(checker, block_at(checker, clause->u.filter_offset));
                grew = IRON_TRUE;
            }
        }
    } while (grew);
    return IRON_TRUE;
}

/* The entry state of every reachable handler and filter: the exception object for a catch, a filter and a filtered
 * handler, empty for a finally or fault handler. */
static iron_bool seed_handlers(ir_checker_t *checker)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];
        iron_u32 kind = clause_kind(clause);
        iron_u32 starts[2];
        iron_u32 start_count = 0;
        iron_u32 s;

        starts[start_count++] = clause->handler_offset;
        if (kind == IRON_EX_CLAUSE_FILTER) {
            starts[start_count++] = clause->u.filter_offset;
        }
        for (s = 0; s < start_count; s++) {
            ir_block_t *block = block_at(checker, starts[s]);

            if (!block->reachable || block->has_state) {
                continue;
            }
            checker->depth = 0;
            if (kind == IRON_EX_CLAUSE_EXCEPTION || kind == IRON_EX_CLAUSE_FILTER) {
                ir_entry_t exception = entry_of_kind(K_O);

                if (kind == IRON_EX_CLAUSE_EXCEPTION) {
                    exception.type = iron_exec_resolve_type_token(checker->thread, clause->u.class_token);
                    if (!exception.type) {
                        return unresolved(checker, clause->handler_offset, clause->u.class_token, "catch type does not resolve");
                    }
                }
                checker->stack[checker->depth++] = exception;
            }
            if (!propagate(checker, starts[s], starts[s])) {
                return IRON_FALSE;
            }
        }
    }
    return IRON_TRUE;
}

static iron_bool is_handler_start(const ir_checker_t *checker, iron_u32 offset)
{
    iron_u32 index;

    for (index = 0; index < checker->body->exception_count; index++) {
        const iron_exception_clause_t *clause = &checker->body->exceptions[index];

        if (clause->handler_offset == offset || (clause_kind(clause) == IRON_EX_CLAUSE_FILTER && clause->u.filter_offset == offset)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* III.1.7.5: one forward pass in IL order fixes every reachable block's entry depth. A block no earlier branch reached
 * and nothing falls into is entered with an empty stack; a block whose only predecessors come later waits for them
 * (the worklist). Merges at blocks already simulated re-run them until no kind changes. */
static iron_bool simulate(ir_checker_t *checker)
{
    iron_u32 b;

    if (!mark_reachable(checker) || !seed_handlers(checker)) {
        return IRON_FALSE;
    }
    checker->blocks[0].has_state = IRON_TRUE;
    checker->blocks[0].depth = 0;
    for (b = 0; b < checker->block_count; b++) {
        ir_block_t *block = &checker->blocks[b];

        if (!block->reachable) {
            continue;
        }
        if (!block->has_state && b != 0 && !falls_through(checker->insns[block->first - 1].opcode) &&
            !is_handler_start(checker, checker->insns[block->first].offset)) {
            block->has_state = IRON_TRUE;
            block->depth = 0;
        }
        if (block->has_state && !block->simulated && !simulate_block(checker, block)) {
            return IRON_FALSE;
        }
        while (checker->worklist_count != 0) {
            ir_block_t *again = &checker->blocks[checker->worklist[--checker->worklist_count]];

            again->queued = IRON_FALSE;
            if (again->first <= block->first && !simulate_block(checker, again)) {
                return IRON_FALSE;
            }
        }
    }
    return IRON_TRUE;
}


static iron_bool prepare_arguments(ir_checker_t *checker)
{
    iron_runtime_method_t *method = checker->method;
    iron_bool has_this = (method->attrs & IRON_METHOD_STATIC) == 0;
    iron_u32 index;

    if (!IRON_RESULT_OK(iron_method_load_signature(method))) {
        return unresolved(checker, 0, method->token, "method signature does not resolve");
    }
    checker->arg_count = method->param_count + (has_this ? 1u : 0u);
    checker->arg_types = (iron_runtime_type_t **)allocate_zeroed(checker, checker->arg_count, sizeof(iron_runtime_type_t *));
    if (!checker->arg_types) {
        return out_of_memory(checker);
    }
    if (has_this) {
        iron_runtime_type_t *owner = method->declaring_type;

        checker->arg_types[0] = owner;
        checker->this_is_byref = owner && (owner->kind == IRON_KIND_VALUETYPE || owner->kind == IRON_KIND_ENUM);
    }
    for (index = 0; index < method->param_count; index++) {
        checker->arg_types[index + (has_this ? 1u : 0u)] = method->params && method->params[index] ? method->params[index]->param_type : NULL;
    }
    return IRON_TRUE;
}

static void release(ir_checker_t *checker)
{
    iron_size code_entries = (iron_size)checker->code_size + 1;

    if (checker->offset_flags) {
        iron_free(checker->allocator, checker->offset_flags, code_entries * sizeof(iron_u8));
    }
    if (checker->offset_insn) {
        iron_free(checker->allocator, checker->offset_insn, code_entries * sizeof(iron_u32));
    }
    if (checker->insns) {
        iron_free(checker->allocator, checker->insns, (checker->code_size ? checker->code_size : 1u) * sizeof(ir_insn_t));
    }
    if (checker->blocks) {
        iron_free(checker->allocator, checker->blocks, (checker->block_count ? checker->block_count : 1u) * sizeof(ir_block_t));
    }
    if (checker->offset_block) {
        iron_free(checker->allocator, checker->offset_block, code_entries * sizeof(iron_u32));
    }
    if (checker->worklist) {
        iron_free(checker->allocator, checker->worklist, (checker->block_count ? checker->block_count : 1u) * sizeof(iron_u32));
    }
    if (checker->pool) {
        iron_size entries = (iron_size)(checker->block_count ? checker->block_count : 1u) * (checker->max_stack + 1u);

        iron_free(checker->allocator, checker->pool, entries * sizeof(ir_entry_t));
    }
    if (checker->stack) {
        iron_free(checker->allocator, checker->stack, ((iron_size)checker->max_stack + 1u) * sizeof(ir_entry_t));
    }
    if (checker->arg_types) {
        iron_free(checker->allocator, checker->arg_types, (checker->arg_count ? checker->arg_count : 1u) * sizeof(iron_runtime_type_t *));
    }
}

iron_ir_check_result_t iron_ir_check_method(iron_thread_context_t *thread, iron_runtime_method_t *method)
{
    ir_checker_t checker;
    iron_stack_frame_t frame;

    memset(&checker, 0, sizeof(checker));
    checker.result.status = IRON_IR_CHECK_OK;
    if (!thread || !method || !method->body || !method->body->code || !method->declaring_type || !method->declaring_type->module ||
        !method->declaring_type->module->assembly) {
        checker.result.status = IRON_IR_CHECK_INVALID;
        checker.result.reason = "method without an IL body";
        return checker.result;
    }
    checker.thread = thread;
    checker.allocator = thread->exec_ctx->allocator;
    checker.method = method;
    checker.body = method->body;
    checker.code = method->body->code;
    checker.code_size = method->body->code_size;
    checker.max_stack = method->body->max_stack;
    if (checker.code_size == 0) {
        checker.result.status = IRON_IR_CHECK_INVALID;
        checker.result.reason = "empty method body";
        return checker.result;
    }

    /* The resolvers work in the current frame's method (exec_internal.h). */
    memset(&frame, 0, sizeof(frame));
    frame.method = method;
    frame.code = checker.code;
    frame.code_size = checker.code_size;
    frame.prev = thread->current_frame;
    thread->current_frame = &frame;

    if (decode(&checker) && clauses_valid(&checker) && structure_valid(&checker) && load_locals(&checker) &&
        prepare_arguments(&checker) && build_blocks(&checker)) {
        (void)simulate(&checker);
    }

    thread->current_frame = frame.prev;
    release(&checker);
    return checker.result;
}
