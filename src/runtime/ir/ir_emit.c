/*
 * IronNet CLR Interpreter
 * ir_emit.c - The IronIR translator: slot assignment and emission of register IR (docs/design/ironir.md, 4, 5, 6.6)
 *
 * The front end (ir_check.c) has validated the body and computed every block's entry state. The emitter walks the
 * reachable blocks in IL order and replays the front end's simulation instruction by instruction, keeping beside it a
 * lazy view of each stack entry: a value in its temporary slot, a reference to an argument or local slot, or a
 * constant (section 6.6). Instructions take their operands from wherever the value is and write their result to the
 * temporary of its depth, or straight into the local of a following stloc. Every block boundary holds the stack in
 * its temporaries.
 *
 * Migration steps 2 and 3 (section 14) translate methods whose arguments, locals and stack values are numbers and
 * object references and managed pointers (no value types other than numbers yet), without exception clauses: constants,
 * locals, arguments, arithmetic, conversions, comparisons, branches, switch, calls, newobj, fields, statics, vectors,
 * strings, casts, box and unbox.any of numbers, throw and ret. Any other method is reported as unsupported and runs on
 * the old interpreter. The emitter also builds the GC maps of section 4.4: the frame descriptor (the argument, local
 * and hidden slots of reference type) and a stack shape at every safepoint and block start (the temporaries holding a
 * reference there).
 */

#include "ir_front.h"
#include "ir_internal.h"
#include "ir_arith.h"
#include "iron/metadata.h"
#include "iron/runtime.h"
#include "../exec_internal.h"
#include "../loader.h"
#include <string.h>

#define IR_NO_OP 0xFFFFu

#define IR_MAX_SLOTS 65535u

/* How an argument or local is stored: a representation, or a small integer at its own width (design 4.2). */
enum {
    HOME_I4 = IR_REP_I4,
    HOME_I8 = IR_REP_I8,
    HOME_R4 = IR_REP_R4,
    HOME_R8 = IR_REP_R8,
    HOME_REF = IR_REP_REF,
    HOME_BYREF = IR_REP_BYREF,
    HOME_I1,
    HOME_U1,
    HOME_I2,
    HOME_U2,
    HOME_UNSIGNED_NATIVE,          /* native unsigned int and pointers: an int32 stored there is not translated yet */
    HOME_NONE
};

enum {
    VALUE_SLOT,                    /* in slot `slot`: its temporary, or an argument or local not yet copied */
    VALUE_CONST                    /* the constant `c`, not in any slot yet */
};

typedef struct ir_value {
    iron_u8 where;
    iron_u8 kind;                  /* the front end's stack kind */
    iron_u8 rep;
    iron_u16 slot;
    iron_ir_slot_t c;
    iron_runtime_type_t *type;     /* the front end's class of an object, NULL when unknown */
} ir_value_t;

typedef struct ir_fixup {
    iron_u32 instruction;          /* unit index of the branch instruction */
    iron_u32 field;                /* unit index of a 32-bit displacement unit; UINT32_MAX: the 16-bit C field */
    iron_u32 target;               /* IL offset of the target */
} ir_fixup_t;

typedef struct ir_site_use {
    iron_u32 unit;                 /* unit index of the instruction's site pointer */
    iron_runtime_method_t *method;
    iron_runtime_type_t *type;
    iron_u32 arg_slots;
} ir_site_use_t;

typedef struct ir_type_use {
    iron_u32 unit;                 /* unit index of the instruction's type site pointer */
    iron_runtime_type_t *type;
} ir_type_use_t;

typedef struct ir_emitter {
    ir_checker_t *front;
    iron_runtime_method_t *method;
    iron_allocator_t *allocator;
    iron_ir_block_t code_memory;   /* the units emitted so far (8-aligned, design 4.5) */
    iron_ir_unit_t *code;
    iron_u32 count;
    iron_u32 capacity;
    iron_ir_block_t stack_memory;
    ir_value_t *stack;
    iron_u32 depth;
    iron_u32 arg_slots;
    iron_u32 local_slots;
    iron_u32 temp_base;
    iron_u32 frame_slots;
    iron_u8 *homes;                /* HOME_* of each argument and local slot */
    iron_u8 *addressed;            /* whether ldloca or ldarga takes the address of each argument and local slot */
    iron_u32 home_count;
    iron_u8 return_home;           /* HOME_* of the return type, HOME_NONE for void */
    iron_u32 *offset_unit;         /* unit index of the block starting at each IL offset */
    ir_fixup_t *fixups;
    iron_u32 fixup_count;
    iron_u32 fixup_capacity;
    ir_site_use_t *sites;
    iron_u32 site_count;
    iron_u32 site_capacity;
    ir_type_use_t *type_uses;
    iron_u32 type_use_count;
    iron_u32 type_use_capacity;
    iron_ir_shape_t *shapes;
    iron_u32 shape_count;
    iron_u32 shape_capacity;
    iron_u16 *shape_slots;
    iron_u32 shape_slot_count;
    iron_u32 shape_slot_capacity;
    iron_u32 hidden_slots;         /* hidden locals, after the locals */
    iron_u32 newobj_home;          /* the hidden local holding a newobj's object while its constructor runs */
    iron_bool skip_next;           /* the next instruction (a stloc or starg) was folded into this one */
    const char *reason;
} ir_emitter_t;

static iron_bool unsupported(ir_emitter_t *e, const char *reason)
{
    if (!e->reason) {
        e->reason = reason;
    }
    return IRON_FALSE;
}

static iron_bool grow(ir_emitter_t *e, void **array, iron_u32 *capacity, iron_u32 needed, iron_size element)
{
    iron_u32 size = *capacity ? *capacity : 16u;
    void *grown;

    if (needed <= *capacity) {
        return IRON_TRUE;
    }
    while (size < needed) {
        if (size > UINT32_MAX / 2u) {
            return unsupported(e, "method too large");
        }
        size *= 2u;
    }
    grown = iron_alloc(e->allocator, (iron_size)size * element);
    if (!grown) {
        return unsupported(e, "out of memory");
    }
    if (*array) {
        memcpy(grown, *array, (iron_size)*capacity * element);
        iron_free(e->allocator, *array, (iron_size)*capacity * element);
    }
    *array = grown;
    *capacity = size;
    return IRON_TRUE;
}

/* Appends units zeroed units; returns the index of the first. */
static iron_bool emit_units(ir_emitter_t *e, iron_u32 units, iron_u32 *index)
{
    if (e->count > UINT32_MAX / 2u - units) {
        return unsupported(e, "method too large");
    }
    if (e->count + units > e->capacity) {
        iron_u32 capacity = e->capacity ? e->capacity : 64u;
        iron_ir_block_t grown;

        while (capacity < e->count + units) {
            capacity *= 2u;
        }
        if (!iron_ir_block_alloc(e->allocator, (iron_size)capacity * sizeof(iron_ir_unit_t), &grown)) {
            return unsupported(e, "out of memory");
        }
        if (e->count != 0) {
            memcpy(grown.data, e->code, (iron_size)e->count * sizeof(iron_ir_unit_t));
        }
        iron_ir_block_free(e->allocator, &e->code_memory);
        e->code_memory = grown;
        e->code = (iron_ir_unit_t *)grown.data;
        e->capacity = capacity;
    }
    memset(&e->code[e->count], 0, (iron_size)units * sizeof(iron_ir_unit_t));
    *index = e->count;
    e->count += units;
    return IRON_TRUE;
}

static iron_bool record_shape(ir_emitter_t *e, iron_u32 depth);

/* Whether op is an arithmetic or conversion instruction that can throw: a safepoint, since the exception is
 * allocated. Its operands, numbers, are already popped. */
static iron_bool numeric_throws(iron_u32 op)
{
    switch (op) {
#define IR_BINARY(name, member, helper)
#define IR_SHIFT(name, member, helper)
#define IR_BINARY_IMM(name, helper)
#define IR_CHECKED(name, member, helper) case IR_OP_##name:
#define IR_UNARY(name, dst, src, helper)
#define IR_CHECKED_UNARY(name, dst, src, helper) case IR_OP_##name:
#define IR_COMPARE(name, member, helper)
#define IR_BRANCH(name, member, helper)
#define IR_BRANCH_IMM(name, helper)
#define IR_BRANCH1(name, member, taken_if)
#define IR_LOAD(kind, ctype, member)
#define IR_STORE(kind, ctype, member, store)
#define IR_SPECIAL(name, units)
#include "ir_opcodes.def"
#undef IR_BINARY
#undef IR_SHIFT
#undef IR_BINARY_IMM
#undef IR_CHECKED
#undef IR_UNARY
#undef IR_CHECKED_UNARY
#undef IR_COMPARE
#undef IR_BRANCH
#undef IR_BRANCH_IMM
#undef IR_BRANCH1
#undef IR_LOAD
#undef IR_STORE
#undef IR_SPECIAL
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

static iron_bool emit_r(ir_emitter_t *e, iron_u32 op, iron_u32 a, iron_u32 b, iron_u32 c)
{
    iron_u32 at;

    if (numeric_throws(op) && !record_shape(e, e->depth)) {
        return IRON_FALSE;
    }
    if (!emit_units(e, 1, &at)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.op = (uint16_t)op;
    e->code[at].u.r.a = (uint16_t)a;
    e->code[at].u.r.b = (uint16_t)b;
    e->code[at].u.r.c = (uint16_t)c;
    return IRON_TRUE;
}

static iron_bool add_fixup(ir_emitter_t *e, iron_u32 instruction, iron_u32 field, iron_u32 target)
{
    void *fixups = e->fixups;

    if (!grow(e, &fixups, &e->fixup_capacity, e->fixup_count + 1u, sizeof(ir_fixup_t))) {
        return IRON_FALSE;
    }
    e->fixups = (ir_fixup_t *)fixups;
    e->fixups[e->fixup_count].instruction = instruction;
    e->fixups[e->fixup_count].field = field;
    e->fixups[e->fixup_count].target = target;
    e->fixup_count++;
    return IRON_TRUE;
}

static iron_u8 rep_of_kind(iron_u8 kind)
{
    switch (kind) {
        case K_I4: return IR_REP_I4;
        case K_I8: return IR_REP_I8;
        case K_I: return (iron_u8)IR_REP_NATIVE;
        case K_R4: return IR_REP_R4;
        case K_R8: return IR_REP_R8;
        case K_O: case K_NULL: return IR_REP_REF;
        case K_BYREF: return IR_REP_BYREF;
        default: return IR_REP_VOID;
    }
}

static iron_u8 rep_of_home(iron_u8 home)
{
    return home <= HOME_BYREF ? home : home == HOME_UNSIGNED_NATIVE ? (iron_u8)IR_REP_NATIVE : (iron_u8)IR_REP_I4;
}

/* The representation the integer opcodes use for rep: references and managed pointers compare, and managed pointers
 * add and subtract, as native ints (Tables III.2 and III.4). */
static iron_u8 arithmetic_rep(iron_u8 rep)
{
    return rep == IR_REP_REF || rep == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : rep;
}

static iron_bool is_small(iron_u8 home)
{
    return home >= HOME_I1 && home <= HOME_U2;
}

/* III.1.6 (Table III.9) extends an int32 stored into a native unsigned int or pointer with zeros, design 4.2.1 says;
 * C# never leaves that coercion implicit, and until an IL test confirms what .NET does, such a store is not
 * translated (on 64-bit targets, where the extension matters). */
static iron_bool coercion_pending(const ir_value_t *value, iron_u8 home)
{
    return home == HOME_UNSIGNED_NATIVE && value->rep == IR_REP_I4 && IR_REP_NATIVE == IR_REP_I8;
}

/* The home of a value of type; HOME_NONE for a type IronIR does not translate yet (value types other than primitives
 * and enums). */
static iron_u8 home_of_type(const iron_runtime_type_t *type)
{
    if (!type) {
        return HOME_NONE;
    }
    switch (type->element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_U1: return HOME_U1;
        case IRON_TYPE_I1: return HOME_I1;
        case IRON_TYPE_CHAR: case IRON_TYPE_U2: return HOME_U2;
        case IRON_TYPE_I2: return HOME_I2;
        case IRON_TYPE_I4: case IRON_TYPE_U4: return HOME_I4;
        case IRON_TYPE_I8: case IRON_TYPE_U8: return HOME_I8;
        case IRON_TYPE_R4: return HOME_R4;
        case IRON_TYPE_R8: return HOME_R8;
        case IRON_TYPE_I: return (iron_u8)IR_REP_NATIVE;
        case IRON_TYPE_BYREF: return HOME_BYREF;
        default:
            if (iron_ir_is_native_int(type->element_type)) {
                return HOME_UNSIGNED_NATIVE;
            }
            return iron_type_is_managed_reference(type) ? (iron_u8)HOME_REF : (iron_u8)HOME_NONE;
    }
}

iron_ir_rep_t iron_ir_type_rep(const iron_runtime_type_t *type)
{
    iron_u8 home = iron_ir_type_is_void(type) ? (iron_u8)HOME_NONE : home_of_type(type);

    return home == HOME_NONE ? IR_REP_VOID : (iron_ir_rep_t)rep_of_home(home);
}

static iron_u32 temp(const ir_emitter_t *e, iron_u32 depth)
{
    return e->temp_base + depth;
}

/* The conversion between representations an implicit coercion needs (III.1.6, Table III.9; design 4.2.1). */
static iron_u32 coercion(iron_u8 from, iron_u8 to)
{
    /* A managed pointer has the bits of a native int (III.1.5: & converts to and from native int). */
    from = from == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : from;
    to = to == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : to;
    if (from == to) {
        return IR_OP_MOV;
    }
    if (from == IR_REP_I4 && to == IR_REP_I8) {
        return IR_OP_CONV_I4_I8;
    }
    if (from == IR_REP_I8 && to == IR_REP_I4) {
        return IR_OP_CONV_I8_I4;
    }
    if (from == IR_REP_R4 && to == IR_REP_R8) {
        return IR_OP_CONV_R4_R8;
    }
    if (from == IR_REP_R8 && to == IR_REP_R4) {
        return IR_OP_CONV_R8_R4;
    }
    return IR_NO_OP;
}

/* Evaluates a non-throwing unary IR operation on a constant, with the handlers' own rules. */
static iron_bool fold_unary(iron_u32 op, const iron_ir_slot_t *in, iron_ir_slot_t *out)
{
    memset(out, 0, sizeof(*out));
    switch (op) {
#define IR_BINARY(name, member, helper)
#define IR_SHIFT(name, member, helper)
#define IR_BINARY_IMM(name, helper)
#define IR_CHECKED(name, member, helper)
#define IR_UNARY(name, dst, src, helper) case IR_OP_##name: out->v.dst = helper(in->v.src); return IRON_TRUE;
#define IR_CHECKED_UNARY(name, dst, src, helper)
#define IR_COMPARE(name, member, helper)
#define IR_BRANCH(name, member, helper)
#define IR_BRANCH_IMM(name, helper)
#define IR_BRANCH1(name, member, taken_if)
#define IR_LOAD(kind, ctype, member)
#define IR_STORE(kind, ctype, member, store)
#define IR_SPECIAL(name, units)
#include "ir_opcodes.def"
#undef IR_BINARY
#undef IR_SHIFT
#undef IR_BINARY_IMM
#undef IR_CHECKED
#undef IR_UNARY
#undef IR_CHECKED_UNARY
#undef IR_COMPARE
#undef IR_BRANCH
#undef IR_BRANCH_IMM
#undef IR_BRANCH1
#undef IR_LOAD
#undef IR_STORE
#undef IR_SPECIAL
        case IR_OP_MOV:
            *out = *in;
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

static iron_bool emit_constant(ir_emitter_t *e, iron_u32 dst, iron_u8 rep, const iron_ir_slot_t *value)
{
    iron_u32 at;

    if (rep == IR_REP_REF) {
        /* The only reference constant is null (ldnull). */
        return emit_r(e, IR_OP_LDNULL, dst, 0, 0);
    }
    if (rep == IR_REP_I4) {
        if (!emit_units(e, 1, &at)) {
            return IRON_FALSE;
        }
        e->code[at].u.ri.op = IR_OP_LDC_I4;
        e->code[at].u.ri.a = (uint16_t)dst;
        e->code[at].u.ri.i = value->v.i4;
        return IRON_TRUE;
    }
    if (!emit_units(e, 2, &at)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.a = (uint16_t)dst;
    switch (rep) {
        case IR_REP_I8:
            e->code[at].u.r.op = IR_OP_LDC_I8;
            e->code[at + 1].u.i8 = value->v.i8;
            break;
        case IR_REP_R4:
            e->code[at].u.r.op = IR_OP_LDC_R4;
            e->code[at + 1].u.r4 = value->v.r4;
            break;
        default:
            e->code[at].u.r.op = IR_OP_LDC_R8;
            e->code[at + 1].u.r8 = value->v.r8;
            break;
    }
    return IRON_TRUE;
}

/* Writes value, coerced to rep, into slot dst. */
static iron_bool place(ir_emitter_t *e, const ir_value_t *value, iron_u32 dst, iron_u8 rep)
{
    iron_u32 op = coercion(value->rep, rep);

    if (op == IR_NO_OP) {
        return unsupported(e, "implicit coercion between these kinds");
    }
    if (value->where == VALUE_CONST) {
        iron_ir_slot_t converted;

        if (!fold_unary(op, &value->c, &converted)) {
            return unsupported(e, "constant coercion");
        }
        return emit_constant(e, dst, rep, &converted);
    }
    if (op == IR_OP_MOV && value->slot == dst) {
        return IRON_TRUE;
    }
    return emit_r(e, op, dst, value->slot, 0);
}

/* Puts the stack entry at depth into its own temporary, as rep. */
static iron_bool materialize(ir_emitter_t *e, iron_u32 depth, iron_u8 rep)
{
    ir_value_t *value = &e->stack[depth];

    if (value->where == VALUE_SLOT && value->slot == temp(e, depth) && value->rep == rep) {
        return IRON_TRUE;
    }
    if (!place(e, value, temp(e, depth), rep)) {
        return IRON_FALSE;
    }
    value->where = VALUE_SLOT;
    value->slot = (iron_u16)temp(e, depth);
    value->rep = rep;
    return IRON_TRUE;
}

/* A slot holding the stack entry at depth as rep. */
static iron_bool operand(ir_emitter_t *e, iron_u32 depth, iron_u8 rep, iron_u32 *slot)
{
    const ir_value_t *value = &e->stack[depth];

    if (value->where == VALUE_SLOT && value->rep == rep) {
        *slot = value->slot;
        return IRON_TRUE;
    }
    if (!materialize(e, depth, rep)) {
        return IRON_FALSE;
    }
    *slot = temp(e, depth);
    return IRON_TRUE;
}

/* Copies the entries below depth that still read slot home into their temporaries, before home changes. */
static iron_bool spill_home(ir_emitter_t *e, iron_u32 home, iron_u32 depth)
{
    iron_u32 index;

    for (index = 0; index < depth; index++) {
        if (e->stack[index].where == VALUE_SLOT && e->stack[index].slot == home && home != temp(e, index) &&
            !materialize(e, index, e->stack[index].rep)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* Puts the whole stack into its temporaries for a transfer to the block at target, whose entry kinds must be the
 * current ones (a merge that changes a kind, such as int32 with native int, is not translated in step 2). */
static iron_bool flush_to(ir_emitter_t *e, iron_u32 target)
{
    const ir_block_t *block = iron_ir_front_block_at(e->front, target);
    iron_u32 index;

    if (block->depth != e->depth) {
        return unsupported(e, "stack depth at a join");
    }
    for (index = 0; index < e->depth; index++) {
        if (rep_of_kind(block->state[index].kind) != e->stack[index].rep) {
            return unsupported(e, "stack kinds change where control flow joins");
        }
        if (!materialize(e, index, e->stack[index].rep)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static iron_bool flush_to_successors(ir_emitter_t *e, const ir_insn_t *insn)
{
    iron_u32 count = iron_ir_front_target_count(insn);
    iron_u32 index;

    for (index = 0; index < count; index++) {
        iron_u32 target;

        if (!iron_ir_front_target(e->front, insn, index, &target) || !flush_to(e, target)) {
            return unsupported(e, "branch target");
        }
    }
    if (iron_ir_front_falls_through(insn->opcode) && insn->next < e->front->code_size) {
        return flush_to(e, insn->next);
    }
    return IRON_TRUE;
}

static iron_bool push_slot(ir_emitter_t *e, iron_u32 slot, const ir_entry_t *entry)
{
    ir_value_t *value = &e->stack[e->depth++];

    memset(value, 0, sizeof(*value));
    value->where = VALUE_SLOT;
    value->kind = entry->kind;
    value->rep = rep_of_kind(entry->kind);
    value->slot = (iron_u16)slot;
    value->type = entry->kind == K_O ? entry->type : NULL;
    return value->rep != IR_REP_VOID || unsupported(e, "stack value of a kind IronIR does not translate yet");
}

static iron_bool push_constant(ir_emitter_t *e, iron_u8 kind, const iron_ir_slot_t *c)
{
    ir_value_t *value = &e->stack[e->depth++];

    memset(value, 0, sizeof(*value));
    value->where = VALUE_CONST;
    value->kind = kind;
    value->rep = rep_of_kind(kind);
    value->c = *c;
    return IRON_TRUE;
}

/* The kind the front end gave the entry at depth after the current instruction. */
static iron_u8 result_kind(const ir_emitter_t *e, iron_u32 depth)
{
    return e->front->stack[depth].kind;
}

/* Appends to the shape being recorded the temporaries below depth that hold a value of rep. */
static iron_bool record_shape_slots(ir_emitter_t *e, iron_u32 depth, iron_u8 rep)
{
    void *slots = e->shape_slots;
    iron_u32 index;

    for (index = 0; index < depth; index++) {
        const ir_value_t *value = &e->stack[index];

        if (value->rep == rep && value->where == VALUE_SLOT && value->slot == temp(e, index)) {
            if (!grow(e, &slots, &e->shape_slot_capacity, e->shape_slot_count + 1u, sizeof(iron_u16))) {
                return IRON_FALSE;
            }
            e->shape_slots = (iron_u16 *)slots;
            e->shape_slots[e->shape_slot_count++] = value->slot;
        }
    }
    return IRON_TRUE;
}

/* Records the stack shape at the next unit (design 4.4): the temporaries below depth that hold an object reference,
 * then those that hold a managed pointer. Entries still virtual name a local (scanned through the frame descriptor) or
 * the null constant and are not listed. Called before a safepoint instruction is emitted, with its operands still
 * counted, and at every block start, where a backward branch polls. Two shapes at one unit describe the same stack
 * before and after an instruction popped its operands, so the longer one is kept. */
static iron_bool record_shape(ir_emitter_t *e, iron_u32 depth)
{
    void *shapes = e->shapes;
    iron_u32 first = e->shape_slot_count;
    iron_u32 count;
    iron_u32 byref_count;

    if (!record_shape_slots(e, depth, IR_REP_REF)) {
        return IRON_FALSE;
    }
    count = e->shape_slot_count - first;
    if (!record_shape_slots(e, depth, IR_REP_BYREF)) {
        return IRON_FALSE;
    }
    byref_count = e->shape_slot_count - first - count;
    if (e->shape_count != 0 && e->shapes[e->shape_count - 1].unit == e->count) {
        iron_ir_shape_t *last = &e->shapes[e->shape_count - 1];

        if (last->count + last->byref_count >= count + byref_count) {
            e->shape_slot_count = first;
            return IRON_TRUE;
        }
        memmove(&e->shape_slots[last->first], &e->shape_slots[first], (iron_size)(count + byref_count) * sizeof(iron_u16));
        last->count = count;
        last->byref_count = byref_count;
        e->shape_slot_count = last->first + count + byref_count;
        return IRON_TRUE;
    }
    if (count + byref_count == 0) {
        return IRON_TRUE;
    }
    if (!grow(e, &shapes, &e->shape_capacity, e->shape_count + 1u, sizeof(iron_ir_shape_t))) {
        return IRON_FALSE;
    }
    e->shapes = (iron_ir_shape_t *)shapes;
    e->shapes[e->shape_count].unit = e->count;
    e->shapes[e->shape_count].first = first;
    e->shapes[e->shape_count].count = count;
    e->shapes[e->shape_count].byref_count = byref_count;
    e->shape_count++;
    return IRON_TRUE;
}

static iron_bool home_index(const ir_emitter_t *e, const ir_insn_t *insn, iron_u32 *home)
{
    switch (insn->opcode) {
        case IRON_CEE_LDARG_0: case IRON_CEE_LDARG_1: case IRON_CEE_LDARG_2: case IRON_CEE_LDARG_3:
            *home = (iron_u32)(insn->opcode - IRON_CEE_LDARG_0);
            return IRON_TRUE;
        case IRON_CEE_LDLOC_0: case IRON_CEE_LDLOC_1: case IRON_CEE_LDLOC_2: case IRON_CEE_LDLOC_3:
            *home = e->arg_slots + (iron_u32)(insn->opcode - IRON_CEE_LDLOC_0);
            return IRON_TRUE;
        case IRON_CEE_STLOC_0: case IRON_CEE_STLOC_1: case IRON_CEE_STLOC_2: case IRON_CEE_STLOC_3:
            *home = e->arg_slots + (iron_u32)(insn->opcode - IRON_CEE_STLOC_0);
            return IRON_TRUE;
        case IRON_CEE_LDARG_S: case IRON_CEE_LDARG: case IRON_CEE_STARG_S: case IRON_CEE_STARG:
            *home = insn->operand;
            return IRON_TRUE;
        case IRON_CEE_LDLOC_S: case IRON_CEE_LDLOC: case IRON_CEE_STLOC_S: case IRON_CEE_STLOC:
            *home = e->arg_slots + insn->operand;
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

/* The argument or local slot whose address ldarga or ldloca takes. */
static iron_bool address_home(const ir_emitter_t *e, const ir_insn_t *insn, iron_u32 *home)
{
    switch (insn->opcode) {
        case IRON_CEE_LDARGA_S: case IRON_CEE_LDARGA:
            *home = insn->operand;
            return IRON_TRUE;
        case IRON_CEE_LDLOCA_S: case IRON_CEE_LDLOCA:
            *home = e->arg_slots + insn->operand;
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

static iron_bool is_store(iron_opcode_t opcode)
{
    switch (opcode) {
        case IRON_CEE_STLOC_0: case IRON_CEE_STLOC_1: case IRON_CEE_STLOC_2: case IRON_CEE_STLOC_3:
        case IRON_CEE_STLOC_S: case IRON_CEE_STLOC: case IRON_CEE_STARG_S: case IRON_CEE_STARG:
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

/* The slot an instruction producing a value of rep at depth writes: the local or argument of an immediately
 * following stloc or starg in the same block when that store needs no coercion and no stack entry still reads it
 * (design 6.6), the temporary of depth otherwise. */
static iron_u32 destination(ir_emitter_t *e, iron_u32 index, iron_u32 depth, iron_u8 rep)
{
    const ir_insn_t *next;
    iron_u32 home;
    iron_u32 below;

    if (index + 1 >= e->front->insn_count || (e->front->offset_flags[e->front->insns[index + 1].offset] & OFFSET_LEADER) != 0) {
        return temp(e, depth);
    }
    next = &e->front->insns[index + 1];
    if (!is_store(next->opcode) || !home_index(e, next, &home) || home >= e->home_count || e->homes[home] != rep) {
        return temp(e, depth);
    }
    for (below = 0; below < depth; below++) {
        if (e->stack[below].where == VALUE_SLOT && e->stack[below].slot == home) {
            return temp(e, depth);
        }
    }
    e->skip_next = IRON_TRUE;
    return home;
}

/* Records the result of an instruction written to dst at depth (nothing when a following store took it). */
static iron_bool push_result(ir_emitter_t *e, iron_u32 dst, iron_u32 depth)
{
    if (e->skip_next) {
        return IRON_TRUE;
    }
    return push_slot(e, dst, &e->front->stack[depth]);
}

static iron_bool emit_load(ir_emitter_t *e, iron_u32 index, iron_u32 home)
{
    static const iron_u16 small_loads[] = { IR_OP_LD_I1, IR_OP_LD_U1, IR_OP_LD_I2, IR_OP_LD_U2 };
    iron_u32 dst;

    if (home >= e->home_count) {
        return unsupported(e, "argument or local index");
    }
    if (!is_small(e->homes[home])) {
        /* A home whose address is taken may change through a pointer: its value is copied at the load. */
        return push_slot(e, home, &e->front->stack[e->depth]) &&
               (!e->addressed[home] || materialize(e, e->depth - 1, e->stack[e->depth - 1].rep));
    }
    dst = destination(e, index, e->depth, IR_REP_I4);
    return emit_r(e, small_loads[e->homes[home] - HOME_I1], dst, home, 0) && push_result(e, dst, e->depth);
}

static iron_bool emit_store(ir_emitter_t *e, iron_u32 home)
{
    ir_value_t value;
    iron_u8 class_of_home;

    if (home >= e->home_count) {
        return unsupported(e, "argument or local index");
    }
    value = e->stack[--e->depth];
    if (!spill_home(e, home, e->depth)) {
        return IRON_FALSE;
    }
    class_of_home = e->homes[home];
    if (coercion_pending(&value, class_of_home)) {
        return unsupported(e, "int32 stored into a native unsigned int or pointer");
    }
    if (!is_small(class_of_home)) {
        return place(e, &value, home, rep_of_home(class_of_home));
    }
    {
        iron_u32 source;

        e->stack[e->depth] = value;
        if (!operand(e, e->depth, IR_REP_I4, &source)) {
            return IRON_FALSE;
        }
        return emit_r(e, class_of_home == HOME_I1 || class_of_home == HOME_U1 ? IR_OP_ST_1 : IR_OP_ST_2, home, source, 0);
    }
}

/* IR opcodes of an IL operation by representation (I4, I8, R4, R8); IR_NO_OP where Table III.2 or III.5 has none. */
typedef struct ir_op_row {
    iron_opcode_t il;
    iron_u16 ops[4];
    iron_u16 imm;                  /* the int32 form with a 16-bit constant right operand */
    iron_bool commutative;
} ir_op_row_t;

static const ir_op_row_t g_binary_rows[] = {
    { IRON_CEE_ADD, { IR_OP_ADD_I4, IR_OP_ADD_I8, IR_OP_ADD_R4, IR_OP_ADD_R8 }, IR_OP_ADD_I4_IMM, IRON_TRUE },
    { IRON_CEE_SUB, { IR_OP_SUB_I4, IR_OP_SUB_I8, IR_OP_SUB_R4, IR_OP_SUB_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_MUL, { IR_OP_MUL_I4, IR_OP_MUL_I8, IR_OP_MUL_R4, IR_OP_MUL_R8 }, IR_OP_MUL_I4_IMM, IRON_TRUE },
    { IRON_CEE_DIV, { IR_OP_DIV_I4, IR_OP_DIV_I8, IR_OP_DIV_R4, IR_OP_DIV_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_REM, { IR_OP_REM_I4, IR_OP_REM_I8, IR_OP_REM_R4, IR_OP_REM_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_DIV_UN, { IR_OP_DIV_UN_I4, IR_OP_DIV_UN_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_REM_UN, { IR_OP_REM_UN_I4, IR_OP_REM_UN_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_AND, { IR_OP_AND_I4, IR_OP_AND_I8, IR_NO_OP, IR_NO_OP }, IR_OP_AND_I4_IMM, IRON_TRUE },
    { IRON_CEE_OR, { IR_OP_OR_I4, IR_OP_OR_I8, IR_NO_OP, IR_NO_OP }, IR_OP_OR_I4_IMM, IRON_TRUE },
    { IRON_CEE_XOR, { IR_OP_XOR_I4, IR_OP_XOR_I8, IR_NO_OP, IR_NO_OP }, IR_OP_XOR_I4_IMM, IRON_TRUE },
    { IRON_CEE_ADD_OVF, { IR_OP_ADD_OVF_I4, IR_OP_ADD_OVF_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_ADD_OVF_UN, { IR_OP_ADD_OVF_UN_I4, IR_OP_ADD_OVF_UN_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_SUB_OVF, { IR_OP_SUB_OVF_I4, IR_OP_SUB_OVF_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_SUB_OVF_UN, { IR_OP_SUB_OVF_UN_I4, IR_OP_SUB_OVF_UN_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_MUL_OVF, { IR_OP_MUL_OVF_I4, IR_OP_MUL_OVF_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_MUL_OVF_UN, { IR_OP_MUL_OVF_UN_I4, IR_OP_MUL_OVF_UN_I8, IR_NO_OP, IR_NO_OP }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_SHL, { IR_OP_SHL_I4, IR_OP_SHL_I8, IR_NO_OP, IR_NO_OP }, IR_OP_SHL_I4_IMM, IRON_FALSE },
    { IRON_CEE_SHR, { IR_OP_SHR_I4, IR_OP_SHR_I8, IR_NO_OP, IR_NO_OP }, IR_OP_SHR_I4_IMM, IRON_FALSE },
    { IRON_CEE_SHR_UN, { IR_OP_SHR_UN_I4, IR_OP_SHR_UN_I8, IR_NO_OP, IR_NO_OP }, IR_OP_SHR_UN_I4_IMM, IRON_FALSE },
    { IRON_CEE_CEQ, { IR_OP_CEQ_I4, IR_OP_CEQ_I8, IR_OP_CEQ_R4, IR_OP_CEQ_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_CGT, { IR_OP_CGT_I4, IR_OP_CGT_I8, IR_OP_CGT_R4, IR_OP_CGT_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_CGT_UN, { IR_OP_CGT_UN_I4, IR_OP_CGT_UN_I8, IR_OP_CGT_UN_R4, IR_OP_CGT_UN_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_CLT, { IR_OP_CLT_I4, IR_OP_CLT_I8, IR_OP_CLT_R4, IR_OP_CLT_R8 }, IR_NO_OP, IRON_FALSE },
    { IRON_CEE_CLT_UN, { IR_OP_CLT_UN_I4, IR_OP_CLT_UN_I8, IR_OP_CLT_UN_R4, IR_OP_CLT_UN_R8 }, IR_NO_OP, IRON_FALSE },
};

/* Conditional branches; the long and short IL forms share a row. */
static const ir_op_row_t g_branch_rows[] = {
    { IRON_CEE_BEQ, { IR_OP_BEQ_I4, IR_OP_BEQ_I8, IR_OP_BEQ_R4, IR_OP_BEQ_R8 }, IR_OP_BEQ_I4_IMM, IRON_FALSE },
    { IRON_CEE_BNE_UN, { IR_OP_BNE_UN_I4, IR_OP_BNE_UN_I8, IR_OP_BNE_UN_R4, IR_OP_BNE_UN_R8 }, IR_OP_BNE_UN_I4_IMM, IRON_FALSE },
    { IRON_CEE_BGE, { IR_OP_BGE_I4, IR_OP_BGE_I8, IR_OP_BGE_R4, IR_OP_BGE_R8 }, IR_OP_BGE_I4_IMM, IRON_FALSE },
    { IRON_CEE_BGT, { IR_OP_BGT_I4, IR_OP_BGT_I8, IR_OP_BGT_R4, IR_OP_BGT_R8 }, IR_OP_BGT_I4_IMM, IRON_FALSE },
    { IRON_CEE_BLE, { IR_OP_BLE_I4, IR_OP_BLE_I8, IR_OP_BLE_R4, IR_OP_BLE_R8 }, IR_OP_BLE_I4_IMM, IRON_FALSE },
    { IRON_CEE_BLT, { IR_OP_BLT_I4, IR_OP_BLT_I8, IR_OP_BLT_R4, IR_OP_BLT_R8 }, IR_OP_BLT_I4_IMM, IRON_FALSE },
    { IRON_CEE_BGE_UN, { IR_OP_BGE_UN_I4, IR_OP_BGE_UN_I8, IR_OP_BGE_UN_R4, IR_OP_BGE_UN_R8 }, IR_OP_BGE_UN_I4_IMM, IRON_FALSE },
    { IRON_CEE_BGT_UN, { IR_OP_BGT_UN_I4, IR_OP_BGT_UN_I8, IR_OP_BGT_UN_R4, IR_OP_BGT_UN_R8 }, IR_OP_BGT_UN_I4_IMM, IRON_FALSE },
    { IRON_CEE_BLE_UN, { IR_OP_BLE_UN_I4, IR_OP_BLE_UN_I8, IR_OP_BLE_UN_R4, IR_OP_BLE_UN_R8 }, IR_OP_BLE_UN_I4_IMM, IRON_FALSE },
    { IRON_CEE_BLT_UN, { IR_OP_BLT_UN_I4, IR_OP_BLT_UN_I8, IR_OP_BLT_UN_R4, IR_OP_BLT_UN_R8 }, IR_OP_BLT_UN_I4_IMM, IRON_FALSE },
};

static const ir_op_row_t *find_row(const ir_op_row_t *rows, iron_size count, iron_opcode_t il)
{
    iron_size index;

    for (index = 0; index < count; index++) {
        if (rows[index].il == il) {
            return &rows[index];
        }
    }
    return NULL;
}

static iron_opcode_t long_branch(iron_opcode_t opcode)
{
    switch (opcode) {
        case IRON_CEE_BR_S: return IRON_CEE_BR;
        case IRON_CEE_BRFALSE_S: return IRON_CEE_BRFALSE;
        case IRON_CEE_BRTRUE_S: return IRON_CEE_BRTRUE;
        case IRON_CEE_BEQ_S: return IRON_CEE_BEQ;
        case IRON_CEE_BGE_S: return IRON_CEE_BGE;
        case IRON_CEE_BGT_S: return IRON_CEE_BGT;
        case IRON_CEE_BLE_S: return IRON_CEE_BLE;
        case IRON_CEE_BLT_S: return IRON_CEE_BLT;
        case IRON_CEE_BNE_UN_S: return IRON_CEE_BNE_UN;
        case IRON_CEE_BGE_UN_S: return IRON_CEE_BGE_UN;
        case IRON_CEE_BGT_UN_S: return IRON_CEE_BGT_UN;
        case IRON_CEE_BLE_UN_S: return IRON_CEE_BLE_UN;
        case IRON_CEE_BLT_UN_S: return IRON_CEE_BLT_UN;
        default: return opcode;
    }
}

static iron_bool fits_imm16(const ir_value_t *value)
{
    return value->where == VALUE_CONST && value->rep == IR_REP_I4 && value->c.v.i4 >= -32768 && value->c.v.i4 <= 32767;
}

/* The operand representation of a binary operation: both operands are widened to the result's (int32 to native int,
 * float32 to float64), except a shift count, which is an int32. Comparisons take the wider operand. */
static iron_u8 operand_rep(const ir_emitter_t *e, iron_u32 left, iron_u32 right)
{
    iron_u8 a = e->stack[left].rep;
    iron_u8 b = e->stack[right].rep;

    if (a == b) {
        return a;
    }
    if (a == IR_REP_REF || b == IR_REP_REF) {
        return IR_REP_REF;
    }
    if (a == IR_REP_BYREF || b == IR_REP_BYREF) {
        return IR_REP_NATIVE;
    }
    if ((a == IR_REP_I4 || a == IR_REP_I8) && (b == IR_REP_I4 || b == IR_REP_I8)) {
        return IR_REP_I8;
    }
    return IR_REP_R8;
}

static iron_bool emit_binary(ir_emitter_t *e, iron_u32 index, const ir_op_row_t *row)
{
    iron_u32 left = e->depth - 2;
    iron_u32 right = e->depth - 1;
    iron_bool shift = row->il == IRON_CEE_SHL || row->il == IRON_CEE_SHR || row->il == IRON_CEE_SHR_UN;
    iron_bool compare = row->il == IRON_CEE_CEQ || row->il == IRON_CEE_CGT || row->il == IRON_CEE_CGT_UN || row->il == IRON_CEE_CLT ||
                        row->il == IRON_CEE_CLT_UN;
    iron_u8 rep;
    iron_u32 a;
    iron_u32 b;
    iron_u32 dst;

    rep = shift ? e->stack[left].rep : compare ? operand_rep(e, left, right) : rep_of_kind(result_kind(e, left));
    if (rep == IR_REP_VOID || (rep == IR_REP_REF && !compare) || row->ops[arithmetic_rep(rep)] == IR_NO_OP) {
        return unsupported(e, "operand kinds of an arithmetic or comparison instruction");
    }
    if (row->commutative && rep == IR_REP_I4 && fits_imm16(&e->stack[left]) && !fits_imm16(&e->stack[right])) {
        ir_value_t swap = e->stack[left];

        e->stack[left] = e->stack[right];
        e->stack[right] = swap;
    }
    if (rep == IR_REP_I4 && row->imm != IR_NO_OP && fits_imm16(&e->stack[right]) && e->stack[left].rep == IR_REP_I4) {
        if (!operand(e, left, rep, &a)) {
            return IRON_FALSE;
        }
        b = (iron_u32)(uint16_t)(e->stack[right].c.v.i4 & 0xFFFF);
        e->depth -= 2;
        dst = destination(e, index, left, rep);
        return emit_r(e, row->imm, dst, a, b) && push_result(e, dst, left);
    }
    if (row->il == IRON_CEE_SUB && rep == IR_REP_I4 && e->stack[right].where == VALUE_CONST && e->stack[right].rep == IR_REP_I4 &&
        e->stack[right].c.v.i4 > -32768 && e->stack[right].c.v.i4 <= 32768) {
        if (!operand(e, left, rep, &a)) {
            return IRON_FALSE;
        }
        b = (iron_u32)(uint16_t)((-e->stack[right].c.v.i4) & 0xFFFF);
        e->depth -= 2;
        dst = destination(e, index, left, rep);
        return emit_r(e, IR_OP_ADD_I4_IMM, dst, a, b) && push_result(e, dst, left);
    }
    /* The operands of a managed pointer's add or sub (Table III.2) are native ints; the result is a managed pointer. */
    if (!operand(e, left, rep == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : rep, &a) ||
        !operand(e, right, shift ? (iron_u8)IR_REP_I4 : rep == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : rep, &b)) {
        return IRON_FALSE;
    }
    e->depth -= 2;
    dst = destination(e, index, left, compare ? (iron_u8)IR_REP_I4 : rep);
    return emit_r(e, row->ops[arithmetic_rep(rep)], dst, a, b) && push_result(e, dst, left);
}

static iron_bool emit_unary(ir_emitter_t *e, iron_u32 index, iron_u32 op)
{
    iron_u32 depth = e->depth - 1;
    ir_value_t *value = &e->stack[depth];
    iron_u8 kind = result_kind(e, depth);
    iron_u32 source;
    iron_u32 dst;

    if (value->where == VALUE_CONST) {
        iron_ir_slot_t folded;

        if (fold_unary(op, &value->c, &folded)) {
            e->depth--;
            return push_constant(e, kind, &folded);
        }
    }
    if (!operand(e, depth, value->rep, &source)) {
        return IRON_FALSE;
    }
    e->depth--;
    dst = destination(e, index, depth, rep_of_kind(kind));
    return emit_r(e, op, dst, source, 0) && push_result(e, dst, depth);
}

/* Conversion targets in the order of the CONV_<source>_<target> rows. */
enum { T_I1, T_U1, T_I2, T_U2, T_I4, T_U4, T_I8, T_U8, T_R4, T_R8, T_RUN, T_COUNT };

#define IR_CONV_ROW(S) { IR_OP_CONV_##S##_I1, IR_OP_CONV_##S##_U1, IR_OP_CONV_##S##_I2, IR_OP_CONV_##S##_U2, IR_OP_CONV_##S##_I4, \
                         IR_OP_CONV_##S##_U4, IR_OP_CONV_##S##_I8, IR_OP_CONV_##S##_U8, IR_OP_CONV_##S##_R4, IR_OP_CONV_##S##_R8
#define IR_CONV_OVF_ROW(S) { IR_OP_CONV_OVF_##S##_I1, IR_OP_CONV_OVF_##S##_U1, IR_OP_CONV_OVF_##S##_I2, IR_OP_CONV_OVF_##S##_U2, \
                             IR_OP_CONV_OVF_##S##_I4, IR_OP_CONV_OVF_##S##_U4, IR_OP_CONV_OVF_##S##_I8, IR_OP_CONV_OVF_##S##_U8 }

static const iron_u16 g_conversions[4][T_COUNT] = {
    IR_CONV_ROW(I4), IR_OP_CONV_I4_RUN },
    IR_CONV_ROW(I8), IR_OP_CONV_I8_RUN },
    IR_CONV_ROW(R4), IR_NO_OP },
    IR_CONV_ROW(R8), IR_NO_OP },
};

/* Rows: I4, I8, I4 read unsigned, I8 read unsigned, R4, R8. */
static const iron_u16 g_checked_conversions[6][T_U8 + 1] = {
    IR_CONV_OVF_ROW(I4), IR_CONV_OVF_ROW(I8), IR_CONV_OVF_ROW(I4UN), IR_CONV_OVF_ROW(I8UN), IR_CONV_OVF_ROW(R4), IR_CONV_OVF_ROW(R8),
};

/* The target of an IL conversion and whether it is checked and reads its source unsigned. */
static iron_bool conversion_target(iron_opcode_t opcode, iron_u32 *target, iron_bool *checked, iron_bool *unsigned_source)
{
    iron_bool wide = sizeof(void *) == 8;

    *checked = IRON_FALSE;
    *unsigned_source = IRON_FALSE;
    switch (opcode) {
        case IRON_CEE_CONV_I1: *target = T_I1; return IRON_TRUE;
        case IRON_CEE_CONV_U1: *target = T_U1; return IRON_TRUE;
        case IRON_CEE_CONV_I2: *target = T_I2; return IRON_TRUE;
        case IRON_CEE_CONV_U2: *target = T_U2; return IRON_TRUE;
        case IRON_CEE_CONV_I4: *target = T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_U4: *target = T_U4; return IRON_TRUE;
        case IRON_CEE_CONV_I8: *target = T_I8; return IRON_TRUE;
        case IRON_CEE_CONV_U8: *target = T_U8; return IRON_TRUE;
        case IRON_CEE_CONV_I: *target = wide ? T_I8 : T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_U: *target = wide ? T_U8 : T_U4; return IRON_TRUE;
        case IRON_CEE_CONV_R4: *target = T_R4; return IRON_TRUE;
        case IRON_CEE_CONV_R8: *target = T_R8; return IRON_TRUE;
        case IRON_CEE_CONV_R_UN: *target = T_RUN; return IRON_TRUE;
        default: break;
    }
    *checked = IRON_TRUE;
    switch (opcode) {
        case IRON_CEE_CONV_OVF_I1_UN: *unsigned_source = IRON_TRUE; *target = T_I1; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U1_UN: *unsigned_source = IRON_TRUE; *target = T_U1; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I2_UN: *unsigned_source = IRON_TRUE; *target = T_I2; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U2_UN: *unsigned_source = IRON_TRUE; *target = T_U2; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I4_UN: *unsigned_source = IRON_TRUE; *target = T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U4_UN: *unsigned_source = IRON_TRUE; *target = T_U4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I8_UN: *unsigned_source = IRON_TRUE; *target = T_I8; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U8_UN: *unsigned_source = IRON_TRUE; *target = T_U8; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I_UN: *unsigned_source = IRON_TRUE; *target = wide ? T_I8 : T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U_UN: *unsigned_source = IRON_TRUE; *target = wide ? T_U8 : T_U4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I1: *target = T_I1; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U1: *target = T_U1; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I2: *target = T_I2; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U2: *target = T_U2; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I4: *target = T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U4: *target = T_U4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I8: *target = T_I8; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U8: *target = T_U8; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_I: *target = wide ? T_I8 : T_I4; return IRON_TRUE;
        case IRON_CEE_CONV_OVF_U: *target = wide ? T_U8 : T_U4; return IRON_TRUE;
        default: return IRON_FALSE;
    }
}

static iron_bool emit_conversion(ir_emitter_t *e, iron_u32 index, iron_opcode_t opcode)
{
    ir_value_t *value = &e->stack[e->depth - 1];
    /* A managed pointer converts as the native int of its address (III.1.5); the result is no longer tracked. */
    iron_u8 source_rep = value->rep == IR_REP_BYREF ? (iron_u8)IR_REP_NATIVE : value->rep;
    iron_u32 target;
    iron_bool checked;
    iron_bool unsigned_source;
    iron_u32 op;

    if (!conversion_target(opcode, &target, &checked, &unsigned_source) || source_rep > IR_REP_R8) {
        return unsupported(e, "conversion");
    }
    if (!checked) {
        op = g_conversions[source_rep][target];
    } else {
        iron_u32 row = source_rep <= IR_REP_I8 && unsigned_source ? source_rep + 2u : source_rep <= IR_REP_I8 ? source_rep : source_rep + 2u;

        op = g_checked_conversions[row][target];
    }
    if (op == IR_NO_OP) {
        return unsupported(e, "conversion");
    }
    /* A conversion that keeps every bit of its source changes only the stack kind, and the value stays where it is. */
    if (op == IR_OP_CONV_I4_I4 || op == IR_OP_CONV_I4_U4 || op == IR_OP_CONV_I8_I8 || op == IR_OP_CONV_I8_U8 ||
        op == IR_OP_CONV_R4_R4 || op == IR_OP_CONV_R8_R8) {
        value->kind = result_kind(e, e->depth - 1);
        value->rep = source_rep;
        return IRON_TRUE;
    }
    if (checked) {
        iron_u32 depth = e->depth - 1;
        iron_u32 source;
        iron_u32 dst;

        if (!operand(e, depth, source_rep, &source)) {
            return IRON_FALSE;
        }
        e->depth--;
        dst = destination(e, index, depth, rep_of_kind(result_kind(e, depth)));
        return emit_r(e, op, dst, source, 0) && push_result(e, dst, depth);
    }
    return emit_unary(e, index, op);
}

static iron_bool emit_branch(ir_emitter_t *e, const ir_insn_t *insn)
{
    iron_opcode_t opcode = long_branch(insn->opcode);
    iron_u32 target;
    iron_u32 at = e->count;
    iron_u32 op;
    iron_u32 a = 0;
    iron_u32 b = 0;

    if (!iron_ir_front_target(e->front, insn, 0, &target)) {
        return unsupported(e, "branch target");
    }
    if (opcode == IRON_CEE_BR) {
        op = IR_OP_BR;
    } else if (opcode == IRON_CEE_BRTRUE || opcode == IRON_CEE_BRFALSE) {
        iron_u8 rep = e->stack[e->depth - 1].rep;

        if (rep != IR_REP_I4 && rep != IR_REP_I8 && rep != IR_REP_REF) {
            return unsupported(e, "brtrue or brfalse of this kind");
        }
        if (!operand(e, e->depth - 1, rep, &a)) {
            return IRON_FALSE;
        }
        rep = arithmetic_rep(rep);
        op = opcode == IRON_CEE_BRTRUE ? (rep == IR_REP_I4 ? IR_OP_BRTRUE_I4 : IR_OP_BRTRUE_I8)
                                       : (rep == IR_REP_I4 ? IR_OP_BRFALSE_I4 : IR_OP_BRFALSE_I8);
        e->depth--;
    } else {
        const ir_op_row_t *row = find_row(g_branch_rows, sizeof(g_branch_rows) / sizeof(g_branch_rows[0]), opcode);
        iron_u32 left = e->depth - 2;
        iron_u32 right = e->depth - 1;
        iron_u8 rep;

        if (!row) {
            return unsupported(e, "branch");
        }
        rep = operand_rep(e, left, right);
        if (rep > IR_REP_REF || row->ops[arithmetic_rep(rep)] == IR_NO_OP) {
            return unsupported(e, "operand kinds of a branch");
        }
        if (rep == IR_REP_I4 && fits_imm16(&e->stack[right])) {
            if (!operand(e, left, rep, &a)) {
                return IRON_FALSE;
            }
            op = row->imm;
            b = (iron_u32)(uint16_t)(e->stack[right].c.v.i4 & 0xFFFF);
        } else {
            if (!operand(e, left, rep, &a) || !operand(e, right, rep, &b)) {
                return IRON_FALSE;
            }
            op = row->ops[arithmetic_rep(rep)];
        }
        e->depth -= 2;
    }
    if (!flush_to_successors(e, insn)) {
        return IRON_FALSE;
    }
    at = e->count;
    if (op == IR_OP_BR) {
        return emit_r(e, op, 0, 0, 0) && add_fixup(e, at, UINT32_MAX, target);
    }
    if (op == IR_OP_BRTRUE_I4 || op == IR_OP_BRTRUE_I8 || op == IR_OP_BRFALSE_I4 || op == IR_OP_BRFALSE_I8) {
        return emit_r(e, op, a, 0, 0) && add_fixup(e, at, UINT32_MAX, target);
    }
    return emit_r(e, op, a, b, 0) && add_fixup(e, at, UINT32_MAX, target);
}

static iron_bool emit_switch(ir_emitter_t *e, const ir_insn_t *insn)
{
    iron_u32 count = insn->operand;
    iron_u32 source;
    iron_u32 at;
    iron_u32 index;

    if (e->stack[e->depth - 1].rep != IR_REP_I4) {
        return unsupported(e, "switch on a native int");
    }
    if (!operand(e, e->depth - 1, IR_REP_I4, &source)) {
        return IRON_FALSE;
    }
    e->depth--;
    if (!flush_to_successors(e, insn) || count > UINT32_MAX - 2u || !emit_units(e, count + 2u, &at)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.op = IR_OP_SWITCH;
    e->code[at].u.r.a = (uint16_t)source;
    e->code[at + 1].u.i4 = (int32_t)count;
    for (index = 0; index < count; index++) {
        iron_u32 target;

        if (!iron_ir_front_target(e->front, insn, index, &target) || !add_fixup(e, at, at + 2u + index, target)) {
            return unsupported(e, "switch target");
        }
    }
    return IRON_TRUE;
}

static iron_bool emit_return(ir_emitter_t *e)
{
    static const iron_u16 narrow[] = { IR_OP_CONV_I4_I1, IR_OP_CONV_I4_U1, IR_OP_CONV_I4_I2, IR_OP_CONV_I4_U2 };
    iron_u32 source;

    if (e->return_home == HOME_NONE) {
        return emit_r(e, IR_OP_RET_VOID, 0, 0, 0);
    }
    if (coercion_pending(&e->stack[e->depth - 1], e->return_home)) {
        return unsupported(e, "int32 returned as a native unsigned int or pointer");
    }
    if (!operand(e, e->depth - 1, rep_of_home(e->return_home), &source)) {
        return IRON_FALSE;
    }
    e->depth--;
    if (is_small(e->return_home)) {
        if (!emit_r(e, narrow[e->return_home - HOME_I1], temp(e, e->depth), source, 0)) {
            return IRON_FALSE;
        }
        source = temp(e, e->depth);
    }
    return emit_r(e, IR_OP_RET, source, 0, 0);
}

static iron_u32 argument_count(const iron_runtime_method_t *method)
{
    return method->param_count + ((method->attrs & IRON_METHOD_STATIC) == 0 ? 1u : 0u);
}

/* The home of argument index of method, `this` first; HOME_NONE when IronIR does not translate it yet. */
static iron_u8 argument_home(const iron_runtime_method_t *method, iron_u32 index)
{
    iron_runtime_type_t *type = iron_ir_argument_type(method, index);

    /* A value type's `this` is a managed pointer to the value (II.13.3). */
    if (index == 0 && (method->attrs & IRON_METHOD_STATIC) == 0 && !iron_type_is_managed_reference(type)) {
        return HOME_BYREF;
    }
    return home_of_type(type);
}

iron_ir_rep_t iron_ir_argument_rep(const iron_runtime_method_t *method, iron_u32 index)
{
    iron_u8 home = argument_home(method, index);

    return home == HOME_NONE ? IR_REP_VOID : (iron_ir_rep_t)rep_of_home(home);
}

/* Why method's arguments or return value keep it out of IronIR (they must be numbers, object references or managed
 * pointers); NULL when they do not. */
static const char *untranslated_signature(iron_runtime_method_t *method)
{
    iron_u32 index;

    if (!IRON_RESULT_OK(iron_method_load_signature(method))) {
        return "signature does not resolve";
    }
    for (index = 0; index < argument_count(method); index++) {
        if (argument_home(method, index) == HOME_NONE) {
            return "argument that is neither a number, an object reference nor a managed pointer";
        }
    }
    if (!iron_ir_type_is_void(method->return_type) && home_of_type(method->return_type) == HOME_NONE) {
        return "return value that is neither a number, an object reference nor a managed pointer";
    }
    return NULL;
}

/* Whether IronIR calls target from translated code: its arguments and return value are numbers or references. */
static iron_bool callable(iron_runtime_method_t *target)
{
    return target && !target->is_generic_definition && (target->calling_convention & IRON_CALL_KIND_MASK) != IRON_CALL_VARARG &&
           !untranslated_signature(target);
}

/* Whether type's instance layout is known: field offsets and instance sizes are embedded in the code, so they are
 * computed at translation, before the type's first instance may exist. */
static iron_bool laid_out(iron_runtime_type_t *type)
{
    return type->layout_computed || (IRON_RESULT_OK(iron_type_compute_layout(type)) && type->layout_computed);
}

/* Appends a site for the instruction whose site pointer is unit at. */
static iron_bool add_site(ir_emitter_t *e, iron_u32 unit, iron_runtime_method_t *method, iron_runtime_type_t *type)
{
    void *sites = e->sites;

    if (!grow(e, &sites, &e->site_capacity, e->site_count + 1u, sizeof(ir_site_use_t))) {
        return IRON_FALSE;
    }
    e->sites = (ir_site_use_t *)sites;
    e->sites[e->site_count].unit = unit;
    e->sites[e->site_count].method = method;
    e->sites[e->site_count].type = type;
    e->sites[e->site_count].arg_slots = argument_count(method);
    e->site_count++;
    return IRON_TRUE;
}

static iron_bool add_type_site(ir_emitter_t *e, iron_u32 unit, iron_runtime_type_t *type)
{
    void *uses = e->type_uses;

    if (!grow(e, &uses, &e->type_use_capacity, e->type_use_count + 1u, sizeof(ir_type_use_t))) {
        return IRON_FALSE;
    }
    e->type_uses = (ir_type_use_t *)uses;
    e->type_uses[e->type_use_count].unit = unit;
    e->type_uses[e->type_use_count].type = type;
    e->type_use_count++;
    return IRON_TRUE;
}

/* Puts the value at depth into its temporary as the representation of a location of home, with the implicit
 * coercion of III.1.6 (design 4.2.1); small integers travel as int32. */
static iron_bool coerce_to_home(ir_emitter_t *e, iron_u32 depth, iron_u8 home, iron_bool in_temp, iron_u32 *slot)
{
    if (coercion_pending(&e->stack[depth], home)) {
        return unsupported(e, "int32 stored into a native unsigned int or pointer");
    }
    if (in_temp) {
        *slot = temp(e, depth);
        return materialize(e, depth, rep_of_home(home));
    }
    return operand(e, depth, rep_of_home(home), slot);
}

/* Whether an object of static class may be a runtime type descriptor instead of a heap object (System.Type objects
 * are descriptors today, roadmap Stage 1 item 7): its class is unknown or admits System.Type. */
static iron_bool maybe_descriptor(ir_emitter_t *e, iron_runtime_type_t *type)
{
    iron_runtime_type_t *system_type = iron_domain_well_known_type(e->front->thread->exec_ctx->domain, IRON_WELL_KNOWN_TYPE);

    return !type || !system_type || iron_type_is_assignable_to(system_type, type);
}

/* The type-initializer trigger of a call of target (I.8.9.5). */
static iron_type_init_trigger_t call_trigger(const iron_runtime_method_t *target)
{
    if ((target->attrs & IRON_METHOD_STATIC) != 0) {
        return IRON_TYPE_INIT_STATIC_METHOD;
    }
    return target->kind == IRON_METHOD_CONSTRUCTOR ? IRON_TYPE_INIT_CONSTRUCTOR : IRON_TYPE_INIT_INSTANCE_METHOD;
}

/* call, callvirt and newobj (design 7.1, 7.2): the arguments sit in their temporaries from depth base on, the callee's
 * frame starts there, and the result replaces them. */
static iron_bool emit_call(ir_emitter_t *e, const ir_insn_t *insn)
{
    iron_runtime_method_t *target;
    iron_runtime_type_t *owner;
    iron_bool newobj = insn->opcode == IRON_CEE_NEWOBJ;
    iron_u32 count;
    iron_u32 base;
    iron_u32 index;
    iron_u32 at;
    iron_u32 op;
    iron_u32 flags = 0;

    target = iron_exec_resolve_method_token(e->front->thread, insn->operand);
    if (!callable(target)) {
        return unsupported(e, "call of a method whose arguments are not numbers, object references or managed pointers");
    }
    owner = target->declaring_type;
    count = argument_count(target) - (newobj ? 1u : 0u);
    base = e->depth - count;
    if (newobj) {
        if (!owner || owner->kind == IRON_KIND_ARRAY || !iron_type_is_managed_reference(owner) || !laid_out(owner) || owner->instance_size == 0 ||
            (owner->attrs & IRON_TYPE_ABSTRACT) != 0 || iron_type_is_well_known(owner, IRON_WELL_KNOWN_STRING) ||
            (target->attrs & IRON_METHOD_STATIC) != 0) {
            return unsupported(e, "newobj of an array, a string, a value type or an abstract class");
        }
    }
    for (index = 0; index < count; index++) {
        iron_u32 slot;

        if (!coerce_to_home(e, base + index, argument_home(target, index + (newobj ? 1u : 0u)), IRON_TRUE, &slot)) {
            return IRON_FALSE;
        }
    }
    if (!record_shape(e, e->depth)) {
        return IRON_FALSE;
    }
    if (newobj) {
        op = iron_type_init_required(owner, IRON_TYPE_INIT_CONSTRUCTOR) ? IR_OP_NEWOBJ_INIT : IR_OP_NEWOBJ;
    } else if (insn->opcode == IRON_CEE_CALLVIRT) {
        iron_bool is_virtual = (target->attrs & IRON_METHOD_VIRTUAL) != 0 || (owner && owner->kind == IRON_KIND_INTERFACE);

        if ((target->attrs & IRON_METHOD_STATIC) != 0) {
            return unsupported(e, "callvirt of a static method");
        }
        /* A final method, or a method of a sealed class, has one implementation: a direct call (design 7.2). */
        if (is_virtual && owner && owner->kind != IRON_KIND_INTERFACE &&
            ((target->attrs & IRON_METHOD_FINAL) != 0 || (owner->attrs & IRON_TYPE_SEALED) != 0)) {
            is_virtual = IRON_FALSE;
        }
        flags = IR_CALL_NULL_CHECK;
        if (is_virtual) {
            flags |= IR_CALL_VIRTUAL | (maybe_descriptor(e, e->stack[base].type) ? IR_MAYBE_DESCRIPTOR : 0u);
        }
        op = IR_OP_CALLVIRT;
    } else {
        /* Translation never runs a type initializer (design section 3): a callee whose initializer is still due gets
         * the guarded call. */
        op = owner && iron_type_init_required(owner, call_trigger(target)) ? IR_OP_CALL_INIT : IR_OP_CALL;
    }
    if (!emit_units(e, IR_CALL_UNITS, &at) || !add_site(e, at + 1u, target, newobj ? owner : NULL)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.op = (uint16_t)op;
    e->code[at].u.r.a = (uint16_t)temp(e, base);
    e->code[at].u.r.b = (uint16_t)(newobj ? e->newobj_home : flags);
    e->depth = base;
    if (newobj) {
        /* The constructor may overwrite its argument 0 (starg 0): the object comes back from the hidden local, which is
         * cleared so it keeps nothing alive (design 4.2). */
        if (!emit_r(e, IR_OP_MOV, temp(e, base), e->newobj_home, 0) || !emit_r(e, IR_OP_LDNULL, e->newobj_home, 0, 0)) {
            return IRON_FALSE;
        }
        return push_slot(e, temp(e, base), &e->front->stack[base]);
    }
    if (!iron_ir_type_is_void(target->return_type)) {
        return push_slot(e, temp(e, base), &e->front->stack[base]);
    }
    return IRON_TRUE;
}

/* The access kind of a value of type in memory; IR_ACCESS_COUNT for a type IronIR does not access yet (value types
 * other than numbers). store selects the store kinds. */
static iron_u32 access_of_type(const iron_runtime_type_t *type, iron_bool store)
{
    iron_bool wide = sizeof(void *) == 8;

    if (!type) {
        return IR_ACCESS_COUNT;
    }
    switch (type->element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_U1: return store ? IR_ACCESS_S1 : IR_ACCESS_U1;
        case IRON_TYPE_I1: return store ? IR_ACCESS_S1 : IR_ACCESS_I1;
        case IRON_TYPE_CHAR: case IRON_TYPE_U2: return store ? IR_ACCESS_S2 : IR_ACCESS_U2;
        case IRON_TYPE_I2: return store ? IR_ACCESS_S2 : IR_ACCESS_I2;
        case IRON_TYPE_I4: case IRON_TYPE_U4: case IRON_TYPE_R4: return store ? IR_ACCESS_S4 : IR_ACCESS_X4;
        case IRON_TYPE_I8: case IRON_TYPE_U8: case IRON_TYPE_R8: return store ? IR_ACCESS_S8 : IR_ACCESS_X8;
        default:
            if (iron_ir_is_native_int(type->element_type)) {
                return store ? (wide ? IR_ACCESS_S8 : IR_ACCESS_S4) : (wide ? IR_ACCESS_X8 : IR_ACCESS_X4);
            }
            if (iron_type_is_managed_reference(type)) {
                return store ? IR_ACCESS_REF : IR_ACCESS_P;
            }
            return IR_ACCESS_COUNT;
    }
}

/* The access kind of ldelem.<type> and stelem.<type> (III.4.7, III.4.26); IR_ACCESS_COUNT for the token forms. */
static iron_u32 access_of_element_opcode(iron_opcode_t opcode)
{
    iron_bool wide = sizeof(void *) == 8;

    switch (opcode) {
        case IRON_CEE_LDELEM_I1: return IR_ACCESS_I1;
        case IRON_CEE_LDELEM_U1: return IR_ACCESS_U1;
        case IRON_CEE_LDELEM_I2: return IR_ACCESS_I2;
        case IRON_CEE_LDELEM_U2: return IR_ACCESS_U2;
        case IRON_CEE_LDELEM_I4: case IRON_CEE_LDELEM_U4: case IRON_CEE_LDELEM_R4: return IR_ACCESS_X4;
        case IRON_CEE_LDELEM_I8: case IRON_CEE_LDELEM_R8: return IR_ACCESS_X8;
        case IRON_CEE_LDELEM_I: return wide ? IR_ACCESS_X8 : IR_ACCESS_X4;
        case IRON_CEE_LDELEM_REF: return IR_ACCESS_P;
        case IRON_CEE_STELEM_I1: return IR_ACCESS_S1;
        case IRON_CEE_STELEM_I2: return IR_ACCESS_S2;
        case IRON_CEE_STELEM_I4: case IRON_CEE_STELEM_R4: return IR_ACCESS_S4;
        case IRON_CEE_STELEM_I8: case IRON_CEE_STELEM_R8: return IR_ACCESS_S8;
        case IRON_CEE_STELEM_I: return wide ? IR_ACCESS_S8 : IR_ACCESS_S4;
        case IRON_CEE_STELEM_REF: return IR_ACCESS_REF;
        default: return IR_ACCESS_COUNT;
    }
}

/* The home of the element a stelem stores (its value's representation before the store): the token's type, or the
 * type stelem.<type> names. */
static iron_u8 element_home(iron_opcode_t opcode, const iron_runtime_type_t *type)
{
    switch (opcode) {
        case IRON_CEE_STELEM_I1: return HOME_I1;
        case IRON_CEE_STELEM_I2: return HOME_I2;
        case IRON_CEE_STELEM_I4: return HOME_I4;
        case IRON_CEE_STELEM_I8: return HOME_I8;
        case IRON_CEE_STELEM_R4: return HOME_R4;
        case IRON_CEE_STELEM_R8: return HOME_R8;
        case IRON_CEE_STELEM_I: return (iron_u8)IR_REP_NATIVE;
        case IRON_CEE_STELEM_REF: return HOME_REF;
        default: return home_of_type(type);
    }
}

/* Opcodes of the access families, indexed by access kind. */
static const iron_u16 g_field_ops[IR_ACCESS_COUNT] = {
#define IR_LOAD(kind, ctype, member) IR_OP_LDFLD_##kind,
#define IR_STORE(kind, ctype, member, store) IR_OP_STFLD_##kind,
#define IR_BINARY(name, member, helper)
#define IR_SHIFT(name, member, helper)
#define IR_BINARY_IMM(name, helper)
#define IR_CHECKED(name, member, helper)
#define IR_UNARY(name, dst, src, helper)
#define IR_CHECKED_UNARY(name, dst, src, helper)
#define IR_COMPARE(name, member, helper)
#define IR_BRANCH(name, member, helper)
#define IR_BRANCH_IMM(name, helper)
#define IR_BRANCH1(name, member, taken_if)
#define IR_SPECIAL(name, units)
#include "ir_opcodes.def"
#undef IR_LOAD
#undef IR_STORE
};
static const iron_u16 g_static_ops[IR_ACCESS_COUNT] = {
#define IR_LOAD(kind, ctype, member) IR_OP_LDSFLD_##kind,
#define IR_STORE(kind, ctype, member, store) IR_OP_STSFLD_##kind,
#include "ir_opcodes.def"
#undef IR_LOAD
#undef IR_STORE
};
static const iron_u16 g_static_init_ops[IR_ACCESS_COUNT] = {
#define IR_LOAD(kind, ctype, member) IR_OP_LDSFLD_INIT_##kind,
#define IR_STORE(kind, ctype, member, store) IR_OP_STSFLD_INIT_##kind,
#include "ir_opcodes.def"
#undef IR_LOAD
#undef IR_STORE
};
static const iron_u16 g_element_ops[IR_ACCESS_COUNT] = {
#define IR_LOAD(kind, ctype, member) IR_OP_LDELEM_##kind,
#define IR_STORE(kind, ctype, member, store) IR_OP_STELEM_##kind,
#include "ir_opcodes.def"
#undef IR_LOAD
#undef IR_STORE
#undef IR_BINARY
#undef IR_SHIFT
#undef IR_BINARY_IMM
#undef IR_CHECKED
#undef IR_UNARY
#undef IR_CHECKED_UNARY
#undef IR_COMPARE
#undef IR_BRANCH
#undef IR_BRANCH_IMM
#undef IR_BRANCH1
#undef IR_SPECIAL
};

static iron_bool is_load_access(iron_u32 access)
{
    return access <= IR_ACCESS_P;
}

/* The representation an instance field access reads its owner operand as: an object reference for a field of a
 * reference type, a managed pointer or an unmanaged pointer (native int) for one of a value type (III.4.10);
 * IR_REP_VOID for anything else, a value type on the stack included. A native int whose owner is a primitive
 * (IntPtr, UIntPtr) is that value itself, not a pointer to it. */
static iron_u8 owner_operand_rep(const ir_value_t *value, const iron_runtime_type_t *owner)
{
    if (iron_type_is_managed_reference(owner)) {
        return value->rep == IR_REP_REF ? (iron_u8)IR_REP_REF : (iron_u8)IR_REP_VOID;
    }
    if (value->rep == IR_REP_BYREF) {
        return IR_REP_BYREF;
    }
    return value->rep == IR_REP_NATIVE && value->kind == K_I &&
                   (owner->element_type == IRON_TYPE_VALUETYPE || owner->element_type == IRON_TYPE_END)
               ? (iron_u8)IR_REP_NATIVE
               : (iron_u8)IR_REP_VOID;
}

/* ldloca, ldarga (III.3.39, III.3.44): the address of a frame slot. */
static iron_bool emit_address(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_u32 home;
    iron_u32 dst;

    if (!address_home(e, insn, &home) || home >= e->home_count) {
        return unsupported(e, "argument or local index");
    }
    dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
    return emit_r(e, IR_OP_LDA, dst, home, 0) && push_result(e, dst, e->depth);
}

/* ldflda, ldsflda (III.4.11, III.4.29). */
static iron_bool emit_field_address(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_runtime_field_t *field = iron_exec_resolve_field_token(e->front->thread, insn->operand);
    iron_runtime_type_t *owner = field ? field->declaring_type : NULL;
    iron_u32 dst;
    iron_u32 at;

    if (!field || !owner || owner->is_generic_definition) {
        return unsupported(e, "field of a type IronIR does not access yet");
    }
    if (insn->opcode == IRON_CEE_LDSFLDA) {
        iron_bool guarded = iron_type_init_required(owner, IRON_TYPE_INIT_STATIC_FIELD);
        void *address;

        if ((field->attrs & IRON_FIELD_STATIC) == 0 || !iron_field_has_static_storage(field) || iron_field_is_thread_static(field)) {
            return unsupported(e, "static field with RVA, literal or thread-static storage");
        }
        address = iron_field_get_address(field, NULL);
        if (!address) {
            return unsupported(e, "static field without storage");
        }
        if (guarded && !record_shape(e, e->depth)) {
            return IRON_FALSE;
        }
        dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
        if (!emit_units(e, 2, &at)) {
            return IRON_FALSE;
        }
        e->code[at].u.r.op = guarded ? IR_OP_LDSFLDA_INIT : IR_OP_LDSFLDA;
        e->code[at].u.r.a = (uint16_t)dst;
        e->code[at + 1].u.p = guarded ? (void *)field : address;
        return push_result(e, dst, e->depth);
    }
    {
        iron_u8 owner_rep = owner_operand_rep(&e->stack[e->depth - 1], owner);
        iron_u32 object;

        if ((field->attrs & IRON_FIELD_STATIC) != 0 || !laid_out(owner) || field->offset > 0xFFFFu) {
            return unsupported(e, "static field through ldflda, or offset beyond 16 bits");
        }
        if (owner_rep == IR_REP_VOID || !operand(e, e->depth - 1, owner_rep, &object) || !record_shape(e, e->depth)) {
            return unsupported(e, "ldflda of a value type on the stack");
        }
        e->depth--;
        dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
        return emit_r(e, IR_OP_LDFLDA, dst, object, field->offset) && push_result(e, dst, e->depth);
    }
}

/* ldelema (III.4.10). */
static iron_bool emit_element_address(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_runtime_type_t *type = iron_exec_resolve_type_token(e->front->thread, insn->operand);
    iron_u32 array;
    iron_u32 position;
    iron_u32 dst;
    iron_u32 at;

    if (!type) {
        return unsupported(e, "type token");
    }
    if (e->stack[e->depth - 2].rep != IR_REP_REF || e->stack[e->depth - 1].rep != IR_REP_I4) {
        return unsupported(e, "element access with a native int index");
    }
    if (!operand(e, e->depth - 2, IR_REP_REF, &array) || !operand(e, e->depth - 1, IR_REP_I4, &position) || !record_shape(e, e->depth)) {
        return IRON_FALSE;
    }
    e->depth -= 2;
    dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
    if (!emit_units(e, 2, &at)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.op = IR_OP_LDELEMA;
    e->code[at].u.r.a = (uint16_t)dst;
    e->code[at].u.r.b = (uint16_t)array;
    e->code[at].u.r.c = (uint16_t)position;
    e->code[at + 1].u.p = iron_type_is_managed_reference(type) ? (void *)type : NULL;
    return push_result(e, dst, e->depth);
}

/* The type ldind.<type> and stind.<type> access (III.4.8, III.4.27) as an element type, IRON_TYPE_END for ldobj and
 * stobj, whose token names it. */
static iron_element_type_t indirect_element_type(iron_opcode_t opcode)
{
    switch (opcode) {
        case IRON_CEE_LDIND_I1: case IRON_CEE_STIND_I1: return IRON_TYPE_I1;
        case IRON_CEE_LDIND_U1: return IRON_TYPE_U1;
        case IRON_CEE_LDIND_I2: case IRON_CEE_STIND_I2: return IRON_TYPE_I2;
        case IRON_CEE_LDIND_U2: return IRON_TYPE_U2;
        case IRON_CEE_LDIND_I4: case IRON_CEE_STIND_I4: return IRON_TYPE_I4;
        case IRON_CEE_LDIND_U4: return IRON_TYPE_U4;
        case IRON_CEE_LDIND_I8: case IRON_CEE_STIND_I8: return IRON_TYPE_I8;
        case IRON_CEE_LDIND_I: case IRON_CEE_STIND_I: return IRON_TYPE_I;
        case IRON_CEE_LDIND_R4: case IRON_CEE_STIND_R4: return IRON_TYPE_R4;
        case IRON_CEE_LDIND_R8: case IRON_CEE_STIND_R8: return IRON_TYPE_R8;
        case IRON_CEE_LDIND_REF: case IRON_CEE_STIND_REF: return IRON_TYPE_OBJECT;
        default: return IRON_TYPE_END;
    }
}

/* ldind.*, stind.*, ldobj and stobj of numbers and references (III.4.8, III.4.27, III.4.13, III.4.31): the field
 * accesses at offset 0 of the address. */
static iron_bool emit_indirect(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_bool load = insn->opcode == IRON_CEE_LDOBJ || (insn->opcode >= IRON_CEE_LDIND_I1 && insn->opcode <= IRON_CEE_LDIND_REF);
    iron_element_type_t element_type = indirect_element_type(insn->opcode);
    iron_u32 pointer_depth = load ? e->depth - 1 : e->depth - 2;
    iron_u8 pointer_rep = e->stack[pointer_depth].rep;
    iron_u32 access;
    iron_u8 home;
    iron_u32 pointer;
    iron_u32 dst;

    if (element_type == IRON_TYPE_END) {
        iron_runtime_type_t *type = iron_exec_resolve_type_token(e->front->thread, insn->operand);

        if (!type) {
            return unsupported(e, "type token");
        }
        access = access_of_type(type, !load);
        home = home_of_type(type);
    } else if (element_type == IRON_TYPE_OBJECT) {
        access = load ? IR_ACCESS_P : IR_ACCESS_REF;
        home = HOME_REF;
    } else {
        iron_runtime_type_t *type = iron_domain_primitive_type(e->front->thread->exec_ctx->domain, element_type);

        access = access_of_type(type, !load);
        home = home_of_type(type);
    }
    if (access == IR_ACCESS_COUNT || home == HOME_NONE || home == HOME_BYREF) {
        return unsupported(e, "ldobj or stobj of a value type");
    }
    if (pointer_rep != IR_REP_BYREF && pointer_rep != IR_REP_NATIVE) {
        return unsupported(e, "indirect access through this kind");
    }
    if (load) {
        if (!operand(e, pointer_depth, pointer_rep, &pointer) || !record_shape(e, e->depth)) {
            return IRON_FALSE;
        }
        e->depth--;
        dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
        return emit_r(e, g_field_ops[access], dst, pointer, 0) && push_result(e, dst, e->depth);
    }
    {
        iron_u32 value;

        if (!operand(e, pointer_depth, pointer_rep, &pointer) || !coerce_to_home(e, e->depth - 1, home, IRON_FALSE, &value) ||
            !record_shape(e, e->depth)) {
            return IRON_FALSE;
        }
        e->depth -= 2;
        return emit_r(e, g_field_ops[access], pointer, value, 0);
    }
}

/* ldfld, stfld, ldsfld, stsfld (III.4.10, III.4.14, III.4.28, III.4.30): offsets and static addresses resolved at
 * translation, the type initializer guarded (design 10.1). */
static iron_bool emit_field(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_runtime_field_t *field = iron_exec_resolve_field_token(e->front->thread, insn->operand);
    iron_bool is_static = insn->opcode == IRON_CEE_LDSFLD || insn->opcode == IRON_CEE_STSFLD;
    iron_bool load = insn->opcode == IRON_CEE_LDFLD || insn->opcode == IRON_CEE_LDSFLD;
    iron_runtime_type_t *type = field ? iron_field_get_type(field) : NULL;
    iron_runtime_type_t *owner = field ? field->declaring_type : NULL;
    iron_u32 access = access_of_type(type, !load);
    iron_u32 at;

    if (!field || !owner || access == IR_ACCESS_COUNT || owner->is_generic_definition) {
        return unsupported(e, "field of a type IronIR does not access yet");
    }
    if (is_static) {
        iron_bool guarded = iron_type_init_required(owner, IRON_TYPE_INIT_STATIC_FIELD);
        void *address;
        iron_u32 value = 0;

        if ((field->attrs & IRON_FIELD_STATIC) == 0 || !iron_field_has_static_storage(field) || iron_field_is_thread_static(field)) {
            return unsupported(e, "static field with RVA, literal or thread-static storage");
        }
        address = iron_field_get_address(field, NULL);
        if (!address) {
            return unsupported(e, "static field without storage");
        }
        if (!load && !coerce_to_home(e, e->depth - 1, home_of_type(type), IRON_FALSE, &value)) {
            return IRON_FALSE;
        }
        if (guarded && !record_shape(e, e->depth)) {
            return IRON_FALSE;
        }
        if (!load) {
            e->depth--;
        }
        if (load) {
            value = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
        }
        if (!emit_units(e, 2, &at)) {
            return IRON_FALSE;
        }
        e->code[at].u.r.op = guarded ? g_static_init_ops[access] : g_static_ops[access];
        e->code[at].u.r.a = (uint16_t)value;
        if (guarded) {
            e->code[at + 1].u.p = field;
        } else {
            e->code[at + 1].u.p = address;
        }
        return !load || push_result(e, value, e->depth);
    }
    if ((field->attrs & IRON_FIELD_STATIC) != 0 || !laid_out(owner) || field->offset > 0xFFFFu) {
        return unsupported(e, "static field through ldfld, or offset beyond 16 bits");
    }
    if (load) {
        iron_u32 object;
        iron_u32 dst;
        iron_u8 owner_rep = owner_operand_rep(&e->stack[e->depth - 1], owner);

        if (owner_rep == IR_REP_VOID || !operand(e, e->depth - 1, owner_rep, &object) || !record_shape(e, e->depth)) {
            return unsupported(e, "ldfld of a value type on the stack");
        }
        e->depth--;
        dst = destination(e, index, e->depth, rep_of_kind(result_kind(e, e->depth)));
        return emit_r(e, g_field_ops[access], dst, object, field->offset) && push_result(e, dst, e->depth);
    }
    {
        iron_u32 object;
        iron_u32 value;

        iron_u8 owner_rep = owner_operand_rep(&e->stack[e->depth - 2], owner);

        if (owner_rep == IR_REP_VOID) {
            return unsupported(e, "stfld of a value type on the stack");
        }
        if (!operand(e, e->depth - 2, owner_rep, &object) || !coerce_to_home(e, e->depth - 1, home_of_type(type), IRON_FALSE, &value) ||
            !record_shape(e, e->depth)) {
            return IRON_FALSE;
        }
        e->depth -= 2;
        return emit_r(e, g_field_ops[access], object, value, field->offset);
    }
}

/* ldelem.*, stelem.* and ldlen on vectors (III.4.7, III.4.26, III.4.12). */
static iron_bool emit_element(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_u32 access = access_of_element_opcode(insn->opcode);
    iron_runtime_type_t *type = NULL;
    iron_bool load = insn->opcode != IRON_CEE_STELEM && (access == IR_ACCESS_COUNT || is_load_access(access));
    iron_u32 array_depth = e->depth - (load ? 2u : 3u);
    iron_u32 array;
    iron_u32 element;
    iron_u32 value;

    if (access == IR_ACCESS_COUNT) {
        type = iron_exec_resolve_type_token(e->front->thread, insn->operand);
        access = access_of_type(type, !load);
        if (access == IR_ACCESS_COUNT) {
            return unsupported(e, "element of a type IronIR does not access yet");
        }
    }
    if (e->stack[array_depth].rep != IR_REP_REF || e->stack[array_depth + 1].rep != IR_REP_I4) {
        return unsupported(e, "element access with a native int index");
    }
    if (!operand(e, array_depth, IR_REP_REF, &array) || !operand(e, array_depth + 1, IR_REP_I4, &element)) {
        return IRON_FALSE;
    }
    if (!load && !coerce_to_home(e, array_depth + 2, element_home(insn->opcode, type), IRON_FALSE, &value)) {
        return IRON_FALSE;
    }
    if (!record_shape(e, e->depth)) {
        return IRON_FALSE;
    }
    e->depth = array_depth;
    if (load) {
        value = destination(e, index, array_depth, rep_of_kind(result_kind(e, array_depth)));
        return emit_r(e, g_element_ops[access], value, array, element) && push_result(e, value, array_depth);
    }
    if (access == IR_ACCESS_REF && !maybe_descriptor(e, e->stack[array_depth + 2].type)) {
        return emit_r(e, IR_OP_STELEM_REF_HEAP, array, element, value);
    }
    return emit_r(e, g_element_ops[access], array, element, value);
}

/* An instruction with operands A and B and a pointer in its second unit; B is read before A is written. */
static iron_bool emit_with_pointer(ir_emitter_t *e, iron_u32 op, iron_u32 a, iron_u32 b, iron_u32 c, void *pointer)
{
    iron_u32 at;

    if (!emit_units(e, 2, &at)) {
        return IRON_FALSE;
    }
    e->code[at].u.r.op = (uint16_t)op;
    e->code[at].u.r.a = (uint16_t)a;
    e->code[at].u.r.b = (uint16_t)b;
    e->code[at].u.r.c = (uint16_t)c;
    e->code[at + 1].u.p = pointer;
    return IRON_TRUE;
}

/* newarr, ldstr, castclass, isinst, box, unbox.any, throw (III.4). */
static iron_bool emit_object(ir_emitter_t *e, iron_u32 index, const ir_insn_t *insn)
{
    iron_u32 top = e->depth - 1;
    iron_runtime_type_t *type = NULL;
    iron_u32 source;
    iron_u32 dst;

    if (insn->opcode != IRON_CEE_LDSTR && insn->opcode != IRON_CEE_THROW) {
        type = iron_exec_resolve_type_token(e->front->thread, insn->operand);
        if (!type) {
            return unsupported(e, "type token");
        }
    }
    switch (insn->opcode) {
        case IRON_CEE_LDSTR:
            {
                iron_u32 at;

                /* The literal is loaded at the first execution, not here: translation must not allocate, since a
                 * native caller may hold the arguments of the method being translated where no collection sees them. */
                if (!record_shape(e, e->depth)) {
                    return IRON_FALSE;
                }
                dst = destination(e, index, e->depth, IR_REP_REF);
                if (!emit_units(e, 2, &at)) {
                    return IRON_FALSE;
                }
                e->code[at].u.ri.op = IR_OP_LDSTR_INIT;
                e->code[at].u.ri.a = (uint16_t)dst;
                e->code[at].u.ri.i = (int32_t)insn->operand;
                return push_result(e, dst, e->depth);
            }
        case IRON_CEE_THROW:
            if (!operand(e, top, IR_REP_REF, &source) || !record_shape(e, e->depth)) {
                return IRON_FALSE;
            }
            e->depth--;
            return emit_r(e, IR_OP_THROW, source, 0, 0);
        case IRON_CEE_NEWARR:
            if (e->stack[top].rep != IR_REP_I4) {
                return unsupported(e, "newarr with a native int length");
            }
            if (iron_type_storage_size(type) == 0 || !operand(e, top, IR_REP_I4, &source) || !record_shape(e, e->depth)) {
                return unsupported(e, "newarr element type");
            }
            e->depth--;
            dst = destination(e, index, top, IR_REP_REF);
            return emit_with_pointer(e, IR_OP_NEWARR, dst, source, 0, type) && push_result(e, dst, top);
        case IRON_CEE_CASTCLASS: case IRON_CEE_ISINST:
            {
                iron_u32 at;
                iron_runtime_type_t *nullable = iron_type_nullable_argument(type);

                if (nullable) {
                    return unsupported(e, "cast to Nullable<T>");
                }
                if (!operand(e, top, IR_REP_REF, &source) || !record_shape(e, e->depth)) {
                    return IRON_FALSE;
                }
                e->depth--;
                dst = destination(e, index, top, IR_REP_REF);
                at = e->count;
                return emit_with_pointer(e, insn->opcode == IRON_CEE_CASTCLASS ? IR_OP_CASTCLASS : IR_OP_ISINST, dst, source,
                                         maybe_descriptor(e, e->stack[top].type) ? IR_MAYBE_DESCRIPTOR : 0u, NULL) &&
                       add_type_site(e, at + 1u, type) && push_result(e, dst, top);
            }
        case IRON_CEE_BOX:
            if (iron_type_is_managed_reference(type)) {
                /* III.4.1: boxing a reference type leaves the reference as it is. */
                e->stack[top].kind = result_kind(e, top);
                return IRON_TRUE;
            }
            if (iron_type_nullable_argument(type) || access_of_type(type, IRON_TRUE) == IR_ACCESS_COUNT || !laid_out(type) || type->instance_size == 0) {
                return unsupported(e, "box of a value type other than a number");
            }
            if (!coerce_to_home(e, top, home_of_type(type), IRON_FALSE, &source) || !record_shape(e, e->depth)) {
                return IRON_FALSE;
            }
            e->depth--;
            dst = destination(e, index, top, IR_REP_REF);
            return emit_with_pointer(e, IR_OP_BOX, dst, source, access_of_type(type, IRON_TRUE), type) && push_result(e, dst, top);
        default:
            /* unbox.any */
            if (iron_type_is_managed_reference(type)) {
                iron_u32 at;

                /* III.4.33: unbox.any of a reference type is castclass. */
                if (!operand(e, top, IR_REP_REF, &source) || !record_shape(e, e->depth)) {
                    return IRON_FALSE;
                }
                e->depth--;
                dst = destination(e, index, top, IR_REP_REF);
                at = e->count;
                return emit_with_pointer(e, IR_OP_CASTCLASS, dst, source, maybe_descriptor(e, e->stack[top].type) ? IR_MAYBE_DESCRIPTOR : 0u,
                                         NULL) &&
                       add_type_site(e, at + 1u, type) && push_result(e, dst, top);
            }
            if (iron_type_nullable_argument(type) || access_of_type(type, IRON_FALSE) == IR_ACCESS_COUNT) {
                return unsupported(e, "unbox.any of a value type other than a number");
            }
            if (!operand(e, top, IR_REP_REF, &source) || !record_shape(e, e->depth)) {
                return IRON_FALSE;
            }
            e->depth--;
            dst = destination(e, index, top, rep_of_kind(result_kind(e, top)));
            return emit_with_pointer(e, IR_OP_UNBOX_ANY, dst, source, access_of_type(type, IRON_FALSE), type) && push_result(e, dst, top);
    }
}

static iron_bool load_constant(ir_emitter_t *e, const ir_insn_t *insn)
{
    iron_ir_slot_t c;
    const iron_u8 *operand_bytes = e->front->code + insn->next;

    memset(&c, 0, sizeof(c));
    switch (insn->opcode) {
        case IRON_CEE_LDC_I4_S:
            c.v.i4 = ir_sx8(insn->operand);
            return push_constant(e, K_I4, &c);
        case IRON_CEE_LDC_I4:
            c.v.i4 = ir_i4_from_u4(insn->operand);
            return push_constant(e, K_I4, &c);
        case IRON_CEE_LDC_I8:
            c.v.i8 = iron_read_i64_le(operand_bytes - 8);
            return push_constant(e, K_I8, &c);
        case IRON_CEE_LDC_R4:
            c.v.r4 = iron_read_f32_le(operand_bytes - 4);
            return push_constant(e, K_R4, &c);
        case IRON_CEE_LDC_R8:
            c.v.r8 = iron_read_f64_le(operand_bytes - 8);
            return push_constant(e, K_R8, &c);
        default:
            c.v.i4 = (int32_t)insn->opcode - (int32_t)IRON_CEE_LDC_I4_0;
            return push_constant(e, K_I4, &c);
    }
}

/* Emits instruction index; the front end has already applied it to its stack. */
static iron_bool emit_instruction(ir_emitter_t *e, iron_u32 index)
{
    const ir_insn_t *insn = &e->front->insns[index];
    iron_opcode_t opcode = insn->opcode;
    const ir_op_row_t *row;
    iron_u32 home;

    if (insn->prefixes != 0) {
        return unsupported(e, "prefixed instruction");
    }
    switch (opcode) {
        case IRON_CEE_NOP:
            return IRON_TRUE;
        case IRON_CEE_LDARG_0: case IRON_CEE_LDARG_1: case IRON_CEE_LDARG_2: case IRON_CEE_LDARG_3: case IRON_CEE_LDARG_S:
        case IRON_CEE_LDARG: case IRON_CEE_LDLOC_0: case IRON_CEE_LDLOC_1: case IRON_CEE_LDLOC_2: case IRON_CEE_LDLOC_3:
        case IRON_CEE_LDLOC_S: case IRON_CEE_LDLOC:
            return home_index(e, insn, &home) && emit_load(e, index, home);
        case IRON_CEE_STARG_S: case IRON_CEE_STARG: case IRON_CEE_STLOC_0: case IRON_CEE_STLOC_1: case IRON_CEE_STLOC_2:
        case IRON_CEE_STLOC_3: case IRON_CEE_STLOC_S: case IRON_CEE_STLOC:
            return home_index(e, insn, &home) && emit_store(e, home);
        case IRON_CEE_LDC_I4_M1: case IRON_CEE_LDC_I4_0: case IRON_CEE_LDC_I4_1: case IRON_CEE_LDC_I4_2: case IRON_CEE_LDC_I4_3:
        case IRON_CEE_LDC_I4_4: case IRON_CEE_LDC_I4_5: case IRON_CEE_LDC_I4_6: case IRON_CEE_LDC_I4_7: case IRON_CEE_LDC_I4_8:
        case IRON_CEE_LDC_I4_S: case IRON_CEE_LDC_I4: case IRON_CEE_LDC_I8: case IRON_CEE_LDC_R4: case IRON_CEE_LDC_R8:
            return load_constant(e, insn);
        case IRON_CEE_DUP:
            {
                ir_value_t top = e->stack[e->depth - 1];

                if (top.where == VALUE_SLOT && top.slot == temp(e, e->depth - 1)) {
                    if (!emit_r(e, IR_OP_MOV, temp(e, e->depth), top.slot, 0)) {
                        return IRON_FALSE;
                    }
                    top.slot = (iron_u16)temp(e, e->depth);
                }
                e->stack[e->depth++] = top;
                return IRON_TRUE;
            }
        case IRON_CEE_POP:
            e->depth--;
            return IRON_TRUE;
        case IRON_CEE_NEG:
            {
                static const iron_u16 ops[] = { IR_OP_NEG_I4, IR_OP_NEG_I8, IR_OP_NEG_R4, IR_OP_NEG_R8 };
                iron_u8 rep = e->stack[e->depth - 1].rep;

                return rep <= IR_REP_R8 ? emit_unary(e, index, ops[rep]) : unsupported(e, "neg of this kind");
            }
        case IRON_CEE_NOT:
            {
                iron_u8 rep = e->stack[e->depth - 1].rep;

                return rep == IR_REP_I4 ? emit_unary(e, index, IR_OP_NOT_I4)
                     : rep == IR_REP_I8 ? emit_unary(e, index, IR_OP_NOT_I8) : unsupported(e, "not of this kind");
            }
        case IRON_CEE_SWITCH:
            return emit_switch(e, insn);
        case IRON_CEE_CALL: case IRON_CEE_CALLVIRT: case IRON_CEE_NEWOBJ:
            return emit_call(e, insn);
        case IRON_CEE_LDNULL:
            {
                iron_ir_slot_t null_constant;

                memset(&null_constant, 0, sizeof(null_constant));
                return push_constant(e, K_NULL, &null_constant);
            }
        case IRON_CEE_LDSTR: case IRON_CEE_THROW: case IRON_CEE_NEWARR: case IRON_CEE_CASTCLASS: case IRON_CEE_ISINST:
        case IRON_CEE_BOX: case IRON_CEE_UNBOX_ANY:
            return emit_object(e, index, insn);
        case IRON_CEE_LDFLD: case IRON_CEE_STFLD: case IRON_CEE_LDSFLD: case IRON_CEE_STSFLD:
            return emit_field(e, index, insn);
        case IRON_CEE_LDLOCA_S: case IRON_CEE_LDLOCA: case IRON_CEE_LDARGA_S: case IRON_CEE_LDARGA:
            return emit_address(e, index, insn);
        case IRON_CEE_LDFLDA: case IRON_CEE_LDSFLDA:
            return emit_field_address(e, index, insn);
        case IRON_CEE_LDELEMA:
            return emit_element_address(e, index, insn);
        case IRON_CEE_LDIND_I1: case IRON_CEE_LDIND_U1: case IRON_CEE_LDIND_I2: case IRON_CEE_LDIND_U2: case IRON_CEE_LDIND_I4:
        case IRON_CEE_LDIND_U4: case IRON_CEE_LDIND_I8: case IRON_CEE_LDIND_I: case IRON_CEE_LDIND_R4: case IRON_CEE_LDIND_R8:
        case IRON_CEE_LDIND_REF: case IRON_CEE_STIND_REF: case IRON_CEE_STIND_I1: case IRON_CEE_STIND_I2: case IRON_CEE_STIND_I4:
        case IRON_CEE_STIND_I8: case IRON_CEE_STIND_R4: case IRON_CEE_STIND_R8: case IRON_CEE_STIND_I: case IRON_CEE_LDOBJ:
        case IRON_CEE_STOBJ:
            return emit_indirect(e, index, insn);
        case IRON_CEE_LDELEM_I1: case IRON_CEE_LDELEM_U1: case IRON_CEE_LDELEM_I2: case IRON_CEE_LDELEM_U2: case IRON_CEE_LDELEM_I4:
        case IRON_CEE_LDELEM_U4: case IRON_CEE_LDELEM_I8: case IRON_CEE_LDELEM_I: case IRON_CEE_LDELEM_R4: case IRON_CEE_LDELEM_R8:
        case IRON_CEE_LDELEM_REF: case IRON_CEE_LDELEM: case IRON_CEE_STELEM_I: case IRON_CEE_STELEM_I1: case IRON_CEE_STELEM_I2:
        case IRON_CEE_STELEM_I4: case IRON_CEE_STELEM_I8: case IRON_CEE_STELEM_R4: case IRON_CEE_STELEM_R8: case IRON_CEE_STELEM_REF:
        case IRON_CEE_STELEM:
            return emit_element(e, index, insn);
        case IRON_CEE_LDLEN:
            {
                iron_u32 array;
                iron_u32 dst;

                if (e->stack[e->depth - 1].rep != IR_REP_REF || !operand(e, e->depth - 1, IR_REP_REF, &array) || !record_shape(e, e->depth)) {
                    return unsupported(e, "ldlen operand");
                }
                e->depth--;
                dst = destination(e, index, e->depth, (iron_u8)IR_REP_NATIVE);
                return emit_r(e, IR_OP_LDLEN, dst, array, 0) && push_result(e, dst, e->depth);
            }
        case IRON_CEE_RET:
            return emit_return(e);
        default:
            break;
    }
    row = find_row(g_binary_rows, sizeof(g_binary_rows) / sizeof(g_binary_rows[0]), opcode);
    if (row) {
        return emit_binary(e, index, row);
    }
    if (iron_ir_front_target_count(insn) == 1 && opcode != IRON_CEE_LEAVE && opcode != IRON_CEE_LEAVE_S) {
        return emit_branch(e, insn);
    }
    {
        iron_u32 target;
        iron_bool checked;
        iron_bool unsigned_source;

        if (conversion_target(opcode, &target, &checked, &unsigned_source)) {
            return emit_conversion(e, index, opcode);
        }
    }
    /* The reason is the instruction's IL name, so iron.ir-check counts the methods each instruction keeps out. */
    return unsupported(e, iron_opcode_name(opcode));
}

static iron_bool emit_block(ir_emitter_t *e, const ir_block_t *block)
{
    iron_u32 index;

    iron_ir_front_enter_block(e->front, block);
    e->depth = 0;
    for (index = 0; index < block->depth; index++) {
        if (!push_slot(e, temp(e, index), &block->state[index])) {
            return IRON_FALSE;
        }
    }
    e->depth = block->depth;
    e->offset_unit[e->front->insns[block->first].offset] = e->count;
    if (!record_shape(e, e->depth)) {
        return IRON_FALSE;
    }
    for (index = block->first; index <= block->last; index++) {
        const ir_insn_t *insn = &e->front->insns[index];

        e->skip_next = IRON_FALSE;
        if (!iron_ir_front_step(e->front, index)) {
            return unsupported(e, "front end");
        }
        if (!emit_instruction(e, index)) {
            return IRON_FALSE;
        }
        if (e->skip_next) {
            index++;
            insn = &e->front->insns[index];
            if (!iron_ir_front_step(e->front, index)) {
                return unsupported(e, "front end");
            }
        }
        if (e->depth != e->front->depth) {
            return unsupported(e, "emitter and front end disagree on the stack depth");
        }
        if (index == block->last && iron_ir_front_falls_through(insn->opcode) && iron_ir_front_target_count(insn) == 0) {
            if (insn->next >= e->front->code_size || !flush_to(e, insn->next)) {
                return unsupported(e, "fall-through");
            }
        }
    }
    return IRON_TRUE;
}

static iron_bool resolve_fixups(ir_emitter_t *e)
{
    iron_u32 index;

    for (index = 0; index < e->fixup_count; index++) {
        const ir_fixup_t *fixup = &e->fixups[index];
        iron_u32 target = e->offset_unit[fixup->target];
        iron_i64 displacement;

        if (target == UINT32_MAX) {
            return unsupported(e, "branch to a block that was not emitted");
        }
        displacement = (iron_i64)target - (iron_i64)fixup->instruction;
        if (fixup->field != UINT32_MAX) {
            e->code[fixup->field].u.i4 = (int32_t)displacement;
        } else if (displacement < -32768 || displacement > 32767) {
            return unsupported(e, "branch displacement beyond 16 bits");
        } else {
            e->code[fixup->instruction].u.r.c = (uint16_t)((uint32_t)(int32_t)displacement & 0xFFFFu);
        }
    }
    return IRON_TRUE;
}

static iron_size align8(iron_size size)
{
    return (size + 7u) & ~(iron_size)7u;
}

/* Copies the emitted code and tables into the method's one block; every table is 8-aligned within it whatever
 * alignment the allocator gives (design 4.5). */
static struct iron_ir_method *finish(ir_emitter_t *e)
{
    iron_size header = align8(sizeof(struct iron_ir_method));
    iron_size code_bytes = (iron_size)e->count * sizeof(iron_ir_unit_t);
    iron_size site_bytes = align8((iron_size)e->site_count * sizeof(iron_ir_call_site_t));
    iron_size type_site_bytes = align8((iron_size)e->type_use_count * sizeof(iron_ir_type_site_t));
    iron_u32 ref_home_count = e->hidden_slots;
    iron_u32 byref_home_count = 0;
    iron_size ref_home_bytes;
    iron_size byref_home_bytes;
    iron_size shape_bytes = align8((iron_size)e->shape_count * sizeof(iron_ir_shape_t));
    iron_size shape_slot_bytes = align8((iron_size)e->shape_slot_count * sizeof(iron_u16));
    iron_size size;
    iron_ir_block_t memory;
    iron_u8 *base;
    iron_u8 *cursor;
    struct iron_ir_method *ir;
    iron_u32 index;

    for (index = 0; index < e->home_count; index++) {
        ref_home_count += e->homes[index] == HOME_REF ? 1u : 0u;
        byref_home_count += e->homes[index] == HOME_BYREF ? 1u : 0u;
    }
    ref_home_bytes = align8((iron_size)ref_home_count * sizeof(iron_u16));
    byref_home_bytes = align8((iron_size)byref_home_count * sizeof(iron_u16));
    size = header + code_bytes + site_bytes + type_site_bytes + ref_home_bytes + byref_home_bytes + shape_bytes + shape_slot_bytes +
           e->arg_slots + 1u;
    if (!iron_ir_block_alloc(e->allocator, size, &memory)) {
        unsupported(e, "out of memory");
        return NULL;
    }
    base = (iron_u8 *)memory.data;
    memset(base, 0, size);
    ir = (struct iron_ir_method *)(void *)base;
    cursor = base + header;
    ir->code = (iron_ir_unit_t *)(void *)cursor;
    cursor += code_bytes;
    ir->sites = (iron_ir_call_site_t *)(void *)cursor;
    cursor += site_bytes;
    ir->type_sites = (iron_ir_type_site_t *)(void *)cursor;
    cursor += type_site_bytes;
    ir->ref_homes = (iron_u16 *)(void *)cursor;
    cursor += ref_home_bytes;
    ir->byref_homes = (iron_u16 *)(void *)cursor;
    cursor += byref_home_bytes;
    ir->shapes = (iron_ir_shape_t *)(void *)cursor;
    cursor += shape_bytes;
    ir->shape_slots = (iron_u16 *)(void *)cursor;
    cursor += shape_slot_bytes;
    ir->arg_reps = cursor;
    memcpy(ir->code, e->code, code_bytes);
    ir->arg_slots = e->arg_slots;
    ir->local_slots = e->local_slots;
    ir->frame_slots = e->frame_slots;
    ir->method = e->method;
    ir->site_count = e->site_count;
    ir->type_site_count = e->type_use_count;
    ir->shape_count = e->shape_count;
    ir->return_rep = e->return_home == HOME_NONE ? (iron_u8)IR_REP_VOID : rep_of_home(e->return_home);
    ir->allocator = e->allocator;
    ir->memory = memory;
    for (index = 0; index < e->arg_slots; index++) {
        ir->arg_reps[index] = rep_of_home(e->homes[index]);
    }
    for (index = 0; index < e->home_count; index++) {
        if (e->homes[index] == HOME_REF) {
            ir->ref_homes[ir->ref_home_count++] = (iron_u16)index;
        } else if (e->homes[index] == HOME_BYREF) {
            ir->byref_homes[ir->byref_home_count++] = (iron_u16)index;
        }
    }
    if (e->hidden_slots != 0) {
        ir->ref_homes[ir->ref_home_count++] = (iron_u16)e->newobj_home;
    }
    if (e->shape_count != 0) {
        memcpy(ir->shapes, e->shapes, (iron_size)e->shape_count * sizeof(iron_ir_shape_t));
        memcpy(ir->shape_slots, e->shape_slots, (iron_size)e->shape_slot_count * sizeof(iron_u16));
    }
    for (index = 0; index < e->site_count; index++) {
        ir->sites[index].method = e->sites[index].method;
        ir->sites[index].declared = e->sites[index].method;
        ir->sites[index].type = e->sites[index].type;
        ir->sites[index].arg_slots = e->sites[index].arg_slots;
        ir->code[e->sites[index].unit].u.p = &ir->sites[index];
    }
    for (index = 0; index < e->type_use_count; index++) {
        ir->type_sites[index].type = e->type_uses[index].type;
        ir->code[e->type_uses[index].unit].u.p = &ir->type_sites[index];
    }
    return ir;
}

/* Assigns the argument, local and hidden slots (design 4.2) and emits the prologue that narrows small arguments. */
static iron_bool prepare_frame(ir_emitter_t *e)
{
    iron_runtime_method_t *method = e->method;
    iron_u32 index;

    e->arg_slots = argument_count(method);
    e->home_count = e->arg_slots + method->local_count;
    for (index = 0; index < e->front->insn_count; index++) {
        if (e->front->insns[index].opcode == IRON_CEE_NEWOBJ) {
            e->hidden_slots = 1;
            break;
        }
    }
    e->newobj_home = e->home_count;
    e->local_slots = method->local_count + e->hidden_slots;
    e->temp_base = e->arg_slots + e->local_slots;
    /* newobj moves its arguments up one slot to make room for the object (design 7.1). */
    if ((iron_size)e->temp_base + e->front->max_stack + e->hidden_slots > IR_MAX_SLOTS) {
        return unsupported(e, "frame larger than 65535 slots");
    }
    e->frame_slots = e->temp_base + e->front->max_stack + e->hidden_slots;
    e->homes = (iron_u8 *)iron_alloc(e->allocator, (iron_size)e->home_count + 1u);
    e->addressed = (iron_u8 *)iron_alloc(e->allocator, (iron_size)e->home_count + 1u);
    if (iron_ir_block_alloc(e->allocator, ((iron_size)e->front->max_stack + 1u) * sizeof(ir_value_t), &e->stack_memory)) {
        e->stack = (ir_value_t *)e->stack_memory.data;
    }
    e->offset_unit = (iron_u32 *)iron_alloc(e->allocator, ((iron_size)e->front->code_size + 1u) * sizeof(iron_u32));
    if (!e->homes || !e->addressed || !e->stack || !e->offset_unit) {
        return unsupported(e, "out of memory");
    }
    memset(e->addressed, 0, (iron_size)e->home_count + 1u);
    for (index = 0; index < e->front->insn_count; index++) {
        iron_u32 home;

        if (address_home(e, &e->front->insns[index], &home) && home < e->home_count) {
            e->addressed[home] = 1;
        }
    }
    memset(e->offset_unit, 0xFF, ((iron_size)e->front->code_size + 1u) * sizeof(iron_u32));
    for (index = 0; index < e->arg_slots; index++) {
        e->homes[index] = argument_home(method, index);
    }
    for (index = 0; index < method->local_count; index++) {
        e->homes[e->arg_slots + index] = method->locals ? home_of_type(method->locals[index]) : (iron_u8)HOME_NONE;
        if (e->homes[e->arg_slots + index] == HOME_NONE) {
            return unsupported(e, "local that is neither a number, an object reference nor a managed pointer");
        }
    }
    /* iron_ir_unsupported_signature checked the arguments and the return type before the front end ran. */
    e->return_home = iron_ir_type_is_void(method->return_type) ? (iron_u8)HOME_NONE : home_of_type(method->return_type);
    /* Callers pass small integers as int32 stack values; the callee stores them at their width (design 4.2). */
    for (index = 0; index < e->arg_slots; index++) {
        if (is_small(e->homes[index]) &&
            !emit_r(e, e->homes[index] == HOME_I1 || e->homes[index] == HOME_U1 ? IR_OP_ST_1 : IR_OP_ST_2, index, index, 0)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static void release(ir_emitter_t *e)
{
    iron_ir_block_free(e->allocator, &e->code_memory);
    iron_ir_block_free(e->allocator, &e->stack_memory);
    if (e->fixups) {
        iron_free(e->allocator, e->fixups, (iron_size)e->fixup_capacity * sizeof(ir_fixup_t));
    }
    if (e->sites) {
        iron_free(e->allocator, e->sites, (iron_size)e->site_capacity * sizeof(ir_site_use_t));
    }
    if (e->type_uses) {
        iron_free(e->allocator, e->type_uses, (iron_size)e->type_use_capacity * sizeof(ir_type_use_t));
    }
    if (e->shapes) {
        iron_free(e->allocator, e->shapes, (iron_size)e->shape_capacity * sizeof(iron_ir_shape_t));
    }
    if (e->shape_slots) {
        iron_free(e->allocator, e->shape_slots, (iron_size)e->shape_slot_capacity * sizeof(iron_u16));
    }
    if (e->homes) {
        iron_free(e->allocator, e->homes, (iron_size)e->home_count + 1u);
    }
    if (e->addressed) {
        iron_free(e->allocator, e->addressed, (iron_size)e->home_count + 1u);
    }
    if (e->offset_unit) {
        iron_free(e->allocator, e->offset_unit, ((iron_size)e->front->code_size + 1u) * sizeof(iron_u32));
    }
}

const char *iron_ir_unsupported_signature(iron_runtime_method_t *method)
{
    if (method->body && method->body->exception_count != 0) {
        return "exception clauses";
    }
    if ((method->impl_attrs & IRON_IMPL_SYNCHRONIZED) != 0 || (method->calling_convention & IRON_CALL_KIND_MASK) == IRON_CALL_VARARG) {
        return "synchronized or vararg method";
    }
    return untranslated_signature(method);
}

struct iron_ir_method *iron_ir_translate(iron_thread_context_t *thread, iron_runtime_method_t *method, const char **reason)
{
    ir_checker_t front;
    iron_stack_frame_t frame;
    ir_emitter_t emitter;
    struct iron_ir_method *ir = NULL;
    const char *rejected = iron_ir_unsupported_signature(method);

    if (rejected) {
        if (reason) {
            *reason = rejected;
        }
        return NULL;
    }
    iron_ir_front_run(&front, thread, method, &frame);
    memset(&emitter, 0, sizeof(emitter));
    emitter.front = &front;
    emitter.method = method;
    emitter.allocator = thread->exec_ctx->allocator;
    if (front.result.status != IRON_IR_CHECK_OK) {
        emitter.reason = front.result.reason ? front.result.reason : "front end";
    } else if (prepare_frame(&emitter)) {
        iron_u32 index;
        iron_bool ok = IRON_TRUE;

        for (index = 0; ok && index < front.block_count; index++) {
            if (front.blocks[index].reachable) {
                ok = emit_block(&emitter, &front.blocks[index]);
            }
        }
        if (ok && resolve_fixups(&emitter)) {
            ir = finish(&emitter);
        }
    }
    if (reason) {
        *reason = emitter.reason;
    }
    if (emitter.front) {
        release(&emitter);
    }
    iron_ir_front_finish(&front, &frame);
    return ir;
}
