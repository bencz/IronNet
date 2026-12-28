/*
 * IronNet CLR Interpreter
 * ir_internal.h - IronIR data structures shared by the translator (ir_emit.c) and the loop (ir_run.c)
 *
 * The layouts are those of docs/design/ironir.md: 8-byte slots (section 4.1), 8-byte instruction units (section 5.1),
 * frame records kept apart from the slots (section 4.3). None of this is visible outside src/runtime/ir and the
 * execution core; runtime.h only declares the pointer iron_runtime_method_t::ir.
 */

#ifndef IRON_IR_INTERNAL_H
#define IRON_IR_INTERNAL_H

#include "iron/exec.h"
#include <stdint.h>
#include <string.h>

/* A frame slot. A value sits at offset 0 with its own width, so a narrower value occupies the same bytes on little-
 * and big-endian hosts; the alignment is on the member because C11 has no aligned typedefs. */
typedef struct iron_ir_slot {
    _Alignas(8) union {
        int32_t i4;
        int64_t i8;
        float r4;
        double r8;
        void *p;
        int8_t i1;
        uint8_t u1;
        int16_t i2;
        uint16_t u2;
    } v;
} iron_ir_slot_t;
_Static_assert(sizeof(iron_ir_slot_t) == 8 && _Alignof(iron_ir_slot_t) == 8, "slots are 8 bytes, 8-aligned");

/* An instruction unit: an opcode with three 16-bit operands, an opcode with one operand and a 32-bit immediate, or a
 * whole 64-bit or pointer operand. */
typedef struct iron_ir_unit {
    _Alignas(8) union {
        struct { uint16_t op; uint16_t a; uint16_t b; uint16_t c; } r;
        struct { uint16_t op; uint16_t a; int32_t i; } ri;
        int64_t i8;
        double r8;
        int32_t i4;
        float r4;
        void *p;
    } u;
} iron_ir_unit_t;
_Static_assert(sizeof(iron_ir_unit_t) == 8 && _Alignof(iron_ir_unit_t) == 8, "units are 8 bytes, 8-aligned");

typedef enum iron_ir_opcode {
#define IR_BINARY(name, member, helper) IR_OP_##name,
#define IR_SHIFT(name, member, helper) IR_OP_##name,
#define IR_BINARY_IMM(name, helper) IR_OP_##name,
#define IR_CHECKED(name, member, helper) IR_OP_##name,
#define IR_UNARY(name, dst, src, helper) IR_OP_##name,
#define IR_CHECKED_UNARY(name, dst, src, helper) IR_OP_##name,
#define IR_COMPARE(name, member, helper) IR_OP_##name,
#define IR_BRANCH(name, member, helper) IR_OP_##name,
#define IR_BRANCH_IMM(name, helper) IR_OP_##name,
#define IR_BRANCH1(name, member, taken_if) IR_OP_##name,
#define IR_LOAD(kind, ctype, member) IR_OP_LDFLD_##kind, IR_OP_LDSFLD_##kind, IR_OP_LDSFLD_INIT_##kind, IR_OP_LDELEM_##kind,
#define IR_STORE(kind, ctype, member, store) IR_OP_STFLD_##kind, IR_OP_STSFLD_##kind, IR_OP_STSFLD_INIT_##kind, IR_OP_STELEM_##kind,
#define IR_SPECIAL(name, units) IR_OP_##name,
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
    IR_OP_COUNT
} iron_ir_opcode_t;

/* The memory access kinds of the IR_LOAD and IR_STORE rows, in row order: what a field, static, element or box access
 * reads or writes. */
typedef enum iron_ir_access {
#define IR_LOAD(kind, ctype, member) IR_ACCESS_##kind,
#define IR_STORE(kind, ctype, member, store) IR_ACCESS_##kind,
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
    IR_ACCESS_COUNT
} iron_ir_access_t;

/* How a value is held in a slot: the C type an instruction reads and writes. Native int is IR_REP_I8 on 64-bit
 * targets and IR_REP_I4 on 32-bit ones (design 5.2). */
typedef enum iron_ir_rep {
    IR_REP_I4,
    IR_REP_I8,
    IR_REP_R4,
    IR_REP_R8,
    IR_REP_REF,                    /* an object reference (the p member) */
    IR_REP_BYREF,                  /* a managed pointer (the p member): into a frame, an object, statics or memory */
    IR_REP_VT,                     /* a value type other than a number, in iron_ir_value_slots consecutive slots */
    IR_REP_VOID
} iron_ir_rep_t;

#define IR_REP_NATIVE (sizeof(void *) == 8 ? IR_REP_I8 : IR_REP_I4)

/* Whether a value of element type is a native int on the stack: native ints, unmanaged and function pointers. */
static inline iron_bool iron_ir_is_native_int(iron_element_type_t element_type)
{
    return element_type == IRON_TYPE_I || element_type == IRON_TYPE_U || element_type == IRON_TYPE_PTR || element_type == IRON_TYPE_FNPTR;
}

/* The slots a value of value type takes in a frame: its storage rounded up to 8 bytes (design 4.1), at least one. */
static inline iron_u32 iron_ir_value_slots(const iron_runtime_type_t *type)
{
    iron_size size = iron_type_storage_size(type);

    return size == 0 ? 1u : (iron_u32)((size + 7u) / 8u);
}

/* Memory whose first byte is 8-aligned whatever the allocator gives (design 4.5: the core allocator ignores alignment,
 * and m68k's C ABI aligns 8-byte types to 2): an allocation of size + 8 bytes, of which *data is the aligned part. */
typedef struct iron_ir_block {
    void *block;
    iron_size block_size;
    void *data;
} iron_ir_block_t;

static inline iron_bool iron_ir_block_alloc(iron_allocator_t *allocator, iron_size size, iron_ir_block_t *block)
{
    iron_u8 *memory = size <= (iron_size)-1 - 8u ? (iron_u8 *)iron_alloc(allocator, size + 8u) : NULL;

    block->block = memory;
    block->block_size = size + 8u;
    block->data = memory ? memory + ((8u - ((uintptr_t)memory & 7u)) & 7u) : NULL;
    return memory != NULL;
}

static inline void iron_ir_block_free(iron_allocator_t *allocator, iron_ir_block_t *block)
{
    if (block->block) {
        iron_free(allocator, block->block, block->block_size);
    }
    block->block = NULL;
    block->data = NULL;
}

/* A call instruction's target (CALL, CALL_INIT, CALLVIRT, NEWOBJ, NEWOBJ_INIT). method is the method called: the
 * one the instruction names, or for a virtual call the implementation found for the receiver type `type` (a monomorphic
 * inline cache, design 7.2). ir is NULL until the first call translates method; a method IronIR does not run (an
 * internal call, a runtime-implemented delegate method, a method the translator does not support yet) keeps it NULL,
 * sets native and is called through the old interpreter's call path with its arguments marshaled to tagged values
 * (design 7.10). For NEWOBJ, type is the class allocated. */
typedef struct iron_ir_call_site {
    struct iron_ir_method *ir;
    iron_runtime_method_t *method;
    iron_runtime_method_t *declared;   /* the method the instruction names */
    iron_runtime_type_t *type;
    iron_u32 arg_slots;                /* argument slots of method, `this` included */
    iron_u32 arg_count;                /* its arguments, `this` included */
    iron_bool native;
} iron_ir_call_site_t;

/* A type operand with its cache (CASTCLASS, ISINST): the last receiver types that passed and failed the test, so a
 * repeated test does not search the type hierarchy again. */
typedef struct iron_ir_type_site {
    iron_runtime_type_t *type;
    iron_runtime_type_t *pass;
    iron_runtime_type_t *fail;
} iron_ir_type_site_t;

/* A frame slot holding the first byte of a value type with references, scanned through the GC's value callback. */
typedef struct iron_ir_value_home {
    iron_runtime_type_t *type;
    iron_u32 slot;
} iron_ir_value_home_t;

/* The temporaries holding object references and managed pointers at one IR offset (design 4.4): count slot indices
 * of references from iron_ir_method::shape_slots[first], then byref_count of managed pointers, and value_count value
 * types with references from shape_values[value_first]. Shapes are sorted by unit; an offset without a shape has
 * none. */
typedef struct iron_ir_shape {
    iron_u32 unit;
    iron_u32 first;
    iron_u32 count;
    iron_u32 byref_count;
    iron_u32 value_first;
    iron_u32 value_count;
} iron_ir_shape_t;

/* An exception clause in IR units (design 9.1), in the order of the method's table, which puts nested clauses first
 * (II.19). The try block is [try_start, try_end); the handler starts at handler_start and the filter of a filter
 * clause at filter_start. slot is a hidden local: for a catch or filter clause, the exception its handler handles
 * (for rethrow; a root of the frame descriptor), for a finally or fault clause, the return address of its handler
 * (CALLFINALLY, ENDFINALLY). */
typedef struct iron_ir_clause {
    iron_u32 try_start;
    iron_u32 try_end;
    iron_u32 handler_start;
    iron_u32 handler_end;
    iron_u32 filter_start;
    iron_u32 kind;                 /* IRON_EX_CLAUSE_* */
    iron_runtime_type_t *catch_type;
    iron_u16 slot;
} iron_ir_clause_t;

/* A translated method. One allocation holds this header, the code, the sites, the GC maps and the argument kinds. */
struct iron_ir_method {
    iron_ir_unit_t *code;
    iron_u32 arg_slots;            /* arguments, from slot 0, `this` first */
    iron_u32 local_slots;          /* locals and hidden locals, after the arguments; zeroed at entry */
    iron_u32 frame_slots;          /* arguments, locals, hidden locals and temporaries */
    iron_runtime_method_t *method;
    iron_ir_call_site_t *sites;
    iron_u32 site_count;
    iron_ir_type_site_t *type_sites;
    iron_u32 type_site_count;
    iron_u16 *ref_homes;           /* the frame descriptor: argument, local and hidden slots holding object references */
    iron_u32 ref_home_count;
    iron_u16 *byref_homes;         /* and those holding managed pointers */
    iron_u32 byref_home_count;
    iron_ir_value_home_t *value_homes;  /* and those holding value types with references */
    iron_u32 value_home_count;
    iron_ir_shape_t *shapes;
    iron_u32 shape_count;
    iron_u16 *shape_slots;
    iron_ir_value_home_t *shape_values;
    iron_u32 arg_count;            /* arguments, `this` included */
    iron_u16 *arg_offsets;         /* the first slot of each argument */
    iron_u8 *arg_reps;             /* iron_ir_rep_t of each argument, for entries from tagged values */
    iron_u8 return_rep;
    iron_ir_clause_t *clauses;
    iron_u32 clause_count;
    iron_u16 handler_slot;         /* the temporary of depth 0, where a catch or filtered handler finds the exception */
    iron_u16 filter_slot;          /* the same for filters, whose temporaries are the filter region (design 9.2) */
    iron_allocator_t *allocator;
    iron_ir_block_t memory;        /* the allocation holding all of the above */
};

/* Flags of CALLVIRT (field B): the receiver is checked for null; the target is found on the receiver's type; the
 * receiver may be a runtime type descriptor rather than a heap object (its static class admits System.Type), so its
 * type is found through iron_managed_reference_get_type instead of the object header. The last flag is also field C
 * of CASTCLASS and ISINST. */
#define IR_CALL_NULL_CHECK 0x01u
#define IR_CALL_VIRTUAL 0x02u
#define IR_MAYBE_DESCRIPTOR 0x04u

/* Length in units of every call instruction: a callee returns to the instruction after its caller's call. */
#define IR_CALL_UNITS 2

/* A copy of size bytes of a value type, which may hold references, between managed memory and a frame or within either
 * (the ranges may overlap). When both ends and the size are pointer-aligned it moves whole pointer-sized words, one
 * access each, so an aligned reference field is never read or written in parts (ECMA-335 I.12.6.6); any other copy
 * (packed layouts, the 2-byte alignment of m68k) is a memmove. */
static inline void iron_ir_copy_value(void *target, const void *source, iron_size size)
{
    iron_u8 *to = (iron_u8 *)target;
    const iron_u8 *from = (const iron_u8 *)source;
    iron_size offset;

    if ((((uintptr_t)to | (uintptr_t)from | (uintptr_t)size) & (sizeof(void *) - 1u)) != 0) {
        memmove(to, from, size);
    } else if (to <= from || to >= from + size) {
        for (offset = 0; offset < size; offset += sizeof(void *)) {
            void *word;

            memcpy(&word, from + offset, sizeof(word));
            memcpy(to + offset, &word, sizeof(word));
        }
    } else {
        for (offset = size; offset != 0; offset -= sizeof(void *)) {
            void *word;

            memcpy(&word, from + offset - sizeof(void *), sizeof(word));
            memcpy(to + offset - sizeof(void *), &word, sizeof(word));
        }
    }
}

/* Every store of an object reference into managed memory: the one place of the write barrier of roadmap Stage 3
 * (design 4.4); a plain store today. The address may be misaligned in packed layouts. IR_STORE_VALUE copies a value
 * type, which may hold references, to address, in managed memory or a frame: the barrier's second place. */
#define IR_STORE_REF(owner, address, value) ((void)(owner), memcpy((address), &(value), sizeof(void *)))
#define IR_STORE_VALUE(address, source, size) iron_ir_copy_value((address), (source), (size))
#define IR_STORE_PLAIN(owner, address, value) ((void)(owner), memcpy((address), &(value), sizeof(value)))

/* A frame record (design 4.3): one per activation of a translated method, in a stack of record chunks apart from the
 * slots, so a callee's arguments can be the caller's temporaries. */
typedef struct iron_ir_frame {
    struct iron_ir_method *ir;
    iron_ir_slot_t *fp;
    iron_ir_unit_t *pc;                   /* where the frame resumes once its callee returns */
    struct iron_ir_frame *caller;         /* the record below, possibly of an outer activation; NULL at the bottom */
    iron_ir_slot_t *ret;                  /* where RET stores the return value */
    iron_ir_slot_t *slot_limit;           /* end of the slot chunk holding fp */
    struct iron_ir_frame *record_limit;   /* end of the record chunk holding this record */
    struct iron_ir_chunk *slot_chunk;     /* the chunks themselves, for the slow paths that open the next one */
    struct iron_ir_chunk *record_chunk;
    struct iron_stack_frame *old_frame;   /* IR_FRAME_ENTRY: the old interpreter's innermost frame at the entry */
    iron_u32 flags;
} iron_ir_frame_t;

/* The record that started an activation (iron_ir_execute): its RET leaves the loop. */
#define IR_FRAME_ENTRY 0x01u
/* A filter's activation (design 9.2), also IR_FRAME_ENTRY: its fp is the frame of the filter's method, which lies
 * below the frames the exception came from, so its callees' frames start at the end of its caller's frame (the
 * innermost of those, never a filter's record), and its slot_chunk and slot_limit describe the chunk holding it. Its record_limit is the record itself plus one, which sends every
 * call of filter code to place_frame. */
#define IR_FRAME_FILTER 0x02u

/* An exception dispatch in progress (design 9.1): the exception, the handler pass 1 found (target NULL when the
 * exception leaves the activation), and how far pass 2 has come: the frame it reached, the IR unit of that frame where
 * the exception passed, the next clause to consider there, and the finally or fault handler it runs. */
typedef struct iron_ir_dispatch {
    void *exception;
    iron_ir_frame_t *target;
    const iron_ir_clause_t *handler;
    iron_ir_frame_t *frame;
    iron_u32 offset;
    iron_u32 next;
    const iron_ir_clause_t *running;
} iron_ir_dispatch_t;

/* A chunk of a thread's frame stack: slots or frame records. Chunks never move, so a managed pointer to a slot stays
 * valid while its frame lives. */
struct iron_ir_chunk {
    struct iron_ir_chunk *next;
    iron_ir_block_t memory;        /* this header and the chunk's data */
    iron_u8 *base;                 /* 8-aligned */
    iron_u8 *end;
};

/* The IronIR state of a thread: its frame stack and its exception dispatches, innermost last. A dispatch starts while
 * others are suspended in the finally handlers they run or in the filters they test, so they nest; their exceptions
 * are roots. */
struct iron_ir_thread {
    iron_ir_frame_t *top;          /* the innermost record while the loop runs code outside IronIR, else stale */
    struct iron_ir_chunk *slot_chunks;
    struct iron_ir_chunk *record_chunks;
    iron_size reserved;            /* bytes of every chunk, against ctx->ir_stack_limit */
    iron_allocator_t *allocator;
    iron_ir_dispatch_t *dispatches;
    iron_u32 dispatch_count;
    iron_u32 dispatch_capacity;
    iron_u32 resume_budget;        /* nonzero: the loop left to resume state->top at a handler, with these polls left */
};

/* The end of the slots of record's frame: where the frames of its callees and of nested activations may start. */
static inline iron_ir_slot_t *iron_ir_frame_end(const iron_ir_frame_t *record)
{
    const iron_ir_frame_t *frame = (record->flags & IR_FRAME_FILTER) != 0 ? record->caller : record;

    return frame->fp + frame->ir->frame_slots;
}

/* Runs from entry, a record whose RET leaves the loop, until it returns or an exception leaves it (ir_run.c). */
iron_result_t iron_ir_run(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *entry);

/* The record above below (the first of the thread's records when below is NULL), with record_chunk and record_limit
 * set; may open the next record chunk. */
iron_ir_frame_t *iron_ir_place_record(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *below);

/* Starts the dispatch of exception, raised in throwing, the innermost record of the thread, and runs pass 1 (design
 * 9.1, ir_eh.c): the handler it finds, if any, is the target of the new innermost dispatch. */
void iron_ir_dispatch_begin(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *throwing, void *exception);

/* Continues pass 2 of the innermost dispatch: the record that resumes, at its pc, in a finally or fault handler or in
 * the handler of the exception (the dispatch ends then); NULL when the exception leaves the activation whose
 * dispatches start at index base, with the thread's current exception set. */
iron_ir_frame_t *iron_ir_unwind(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_u32 base);

/* Frees the dispatch stack of a thread's IronIR state. */
void iron_ir_dispatch_release(struct iron_ir_thread *state);

/* The type of argument index of method, `this` first for an instance method (its declaring type). */
static inline iron_runtime_type_t *iron_ir_argument_type(const iron_runtime_method_t *method, iron_u32 index)
{
    if ((method->attrs & IRON_METHOD_STATIC) == 0) {
        if (index == 0) {
            return method->declaring_type;
        }
        index--;
    }
    return method->params && method->params[index] ? method->params[index]->param_type : NULL;
}

/* Whether op is a call instruction: during the call, its arguments (from slot A on) belong to the callee's frame. */
static inline iron_bool iron_ir_is_call(iron_u32 op)
{
    return op == IR_OP_CALL || op == IR_OP_CALL_INIT || op == IR_OP_CALLVIRT || op == IR_OP_NEWOBJ || op == IR_OP_NEWOBJ_INIT;
}

/* The shape of ir at unit, NULL when no temporary holds a reference there (a binary search; GC time only). */
const iron_ir_shape_t *iron_ir_find_shape(const struct iron_ir_method *ir, iron_u32 unit);

/* The representation of a value of type in a frame, small integers and enums travelling as int32; IR_REP_VOID for
 * void and for every type IronIR does not translate yet (typed references, value types wider than 65,535 bytes or
 * aligned past 8). */
iron_ir_rep_t iron_ir_type_rep(iron_runtime_type_t *type);

/* The representation of argument index of method in a frame, `this` first; IR_REP_VOID when IronIR does not translate
 * it. */
iron_ir_rep_t iron_ir_argument_rep(const iron_runtime_method_t *method, iron_u32 index);

/* Whether method's signature alone rules out IronIR today (synchronized or vararg, an argument or return value of a
 * type frames do not hold); checked before the front end runs. NULL when not, else the reason. */
const char *iron_ir_unsupported_signature(iron_runtime_method_t *method);

/* Translates method (design section 3); NULL when it cannot be translated yet, with reason set to a static text. Runs
 * under the execution lock; resolves tokens in the method's generic context. */
struct iron_ir_method *iron_ir_translate(iron_thread_context_t *thread, iron_runtime_method_t *method, const char **reason);

/* Frees a method's IR (domain->method_ir_release). */
void iron_ir_release_method(iron_runtime_method_t *method);

/* The IR of method for execution: translated on first use; NULL when IronIR does not run it, which is remembered.
 * Runs under the execution lock. */
struct iron_ir_method *iron_ir_prepare(iron_thread_context_t *thread, iron_runtime_method_t *method);

/* Runs ir with tagged arguments as the old interpreter passes them, and stores a tagged result; the calling thread
 * holds the execution lock. Returns IRON_ERR_EXCEPTION with the thread's current exception set when an exception
 * leaves the method. */
iron_result_t iron_ir_execute(iron_thread_context_t *thread, struct iron_ir_method *ir, const iron_stack_value_t *args,
                              iron_u32 arg_count, iron_stack_value_t *result);

/* Whether args can enter ir: every argument a number, an object reference, a managed pointer or a value type, as the
 * parameter expects. */
iron_bool iron_ir_arguments_supported(const struct iron_ir_method *ir, const iron_stack_value_t *args, iron_u32 arg_count);

/* Frees the IronIR state of a thread (frame chunks). */
void iron_ir_thread_destroy(iron_thread_context_t *thread);

#endif /* IRON_IR_INTERNAL_H */
