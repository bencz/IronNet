/*
 * IronNet CLR Interpreter
 * ir_run.c - The IronIR loop, the frame stack and the entries from the old interpreter (docs/design/ironir.md, 4.3, 7,
 * 11, 12)
 *
 * Each thread owns a segmented frame stack: chunks of slots and chunks of frame records, never moved once allocated,
 * so a pointer into a frame stays valid. A call between translated methods pushes a record and continues the same
 * loop at the callee's first instruction; its arguments are the caller's temporaries, and the callee's return value
 * goes where they were (section 7.1). Only entries from native code (iron_ir_execute) recurse in C.
 *
 * Calls to methods IronIR does not run go through the old interpreter's call path with tagged arguments on the
 * thread's evaluation stack (section 14, step 2), so the old interpreter, internal calls and the runtime's delegate
 * operations see the call exactly as one of their own.
 */

#include "ir_internal.h"
#include "ir_arith.h"
#include "../exec_internal.h"
#include "../loader.h"
#include "../../gc/array_layout.h"
#include "iron/debug.h"
#include "iron/compiler.h"
#include <string.h>

#define IR_SLOT_CHUNK_BYTES ((iron_size)256u * 1024u)
#define IR_RECORD_CHUNK_RECORDS 4096u

typedef struct iron_ir_chunk ir_chunk_t;

/* Markers in method->ir: the method is being translated (a request for it then runs it on the old interpreter), or
 * IronIR does not run it. */
static struct iron_ir_method g_ir_translating;
static struct iron_ir_method g_ir_unsupported;

static struct iron_ir_thread *thread_state(iron_thread_context_t *thread)
{
    struct iron_ir_thread *state = thread->ir;

    if (!state) {
        state = (struct iron_ir_thread *)iron_alloc(thread->allocator, sizeof(*state));
        if (!state) {
            return NULL;
        }
        memset(state, 0, sizeof(*state));
        state->allocator = thread->allocator;
        thread->ir = state;
    }
    return state;
}

static void free_chunks(iron_allocator_t *allocator, ir_chunk_t *chunk)
{
    while (chunk) {
        ir_chunk_t *next = chunk->next;

        iron_ir_block_t memory = chunk->memory;

        iron_ir_block_free(allocator, &memory);
        chunk = next;
    }
}

void iron_ir_thread_destroy(iron_thread_context_t *thread)
{
    struct iron_ir_thread *state = thread ? thread->ir : NULL;

    if (!state) {
        return;
    }
    free_chunks(state->allocator, state->slot_chunks);
    free_chunks(state->allocator, state->record_chunks);
    iron_ir_dispatch_release(state);
    iron_free(state->allocator, state, sizeof(*state));
    thread->ir = NULL;
}

/* The bytes a thread's frame stack may reserve: the context's stack_limit, or less for a thread started with a smaller
 * maximum stack size. */
static iron_size stack_limit(const iron_thread_context_t *thread)
{
    iron_size limit = thread->exec_ctx->ir_stack_limit;

    return thread->max_stack_size != 0 && thread->max_stack_size < limit ? thread->max_stack_size : limit;
}

/* The size of the chunks a list opens: default_bytes, or less under a small limit (a thread's maximum stack size),
 * which both chunk lists share. */
static iron_size chunk_bytes(iron_size default_bytes, iron_size limit)
{
    return default_bytes > limit / 8u ? limit / 8u : default_bytes;
}

/* The chunk after current (the first chunk when current is NULL), with at least bytes of room: the existing next
 * chunk when it is large enough (the frames above the current one are dead), else a new one inserted there. A stack
 * past the thread's limit ends the process as .NET does. */
static ir_chunk_t *next_chunk(iron_thread_context_t *thread, struct iron_ir_thread *state, ir_chunk_t **list, ir_chunk_t *current,
                              iron_size bytes, iron_size default_bytes)
{
    ir_chunk_t *next = current ? current->next : *list;
    ir_chunk_t *chunk;
    iron_size limit = stack_limit(thread);
    iron_size size;
    iron_ir_block_t memory;

    if (next && (iron_size)(next->end - next->base) >= bytes) {
        return next;
    }
    default_bytes = chunk_bytes(default_bytes, limit);
    size = bytes > default_bytes ? bytes : default_bytes;
    if (size > limit || state->reserved > limit - size) {
        iron_fail_fast("Stack overflow.");
    }
    /* The header is padded to 8 bytes so the data after it keeps the block's alignment. */
    if (!iron_ir_block_alloc(state->allocator, ((sizeof(ir_chunk_t) + 7u) & ~(iron_size)7u) + size, &memory)) {
        iron_fail_fast("Stack overflow.");
    }
    chunk = (ir_chunk_t *)memory.data;
    chunk->memory = memory;
    chunk->base = (iron_u8 *)memory.data + ((sizeof(ir_chunk_t) + 7u) & ~(iron_size)7u);
    chunk->end = chunk->base + size;
    chunk->next = next;
    if (current) {
        current->next = chunk;
    } else {
        *list = chunk;
    }
    state->reserved += size;
    return chunk;
}

/* The room of a chunk list above used, an address in chunk: the rest of chunk and the chunks after it, whose frames
 * are dead and which next_chunk reuses. */
static iron_size chunk_room(const ir_chunk_t *chunk, const iron_u8 *used)
{
    iron_size room = (iron_size)(chunk->end - used);

    for (chunk = chunk->next; chunk; chunk = chunk->next) {
        room += (iron_size)(chunk->end - chunk->base);
    }
    return room;
}

/* The bytes of the chunks a list with room bytes free needs to take bytes more, in chunks of default_bytes as
 * next_chunk opens them. */
static iron_size chunks_needed(iron_size room, iron_size bytes, iron_size default_bytes, iron_size limit)
{
    iron_size chunk = chunk_bytes(default_bytes, limit);

    if (room >= bytes) {
        return 0;
    }
    if (chunk == 0) {
        return SIZE_MAX;
    }
    return ((bytes - room + chunk - 1u) / chunk) * chunk;
}

iron_bool iron_ir_stack_sufficient(const iron_thread_context_t *thread, iron_size bytes)
{
    const struct iron_ir_thread *state = thread->ir;
    const iron_ir_frame_t *top = state ? state->top : NULL;
    iron_size limit = stack_limit(thread);
    iron_size free_bytes = state && state->reserved < limit ? limit - state->reserved : 0;
    iron_size slots;
    iron_size records;

    /* Code outside the loop runs with top at its innermost IronIR record, or NULL when it has none. */
    if (!top) {
        return limit >= bytes;
    }
    /* Every frame takes room in both lists, which share the limit: each list takes half of bytes more in the room it
     * has and in whole new chunks, which must all fit in the unreserved part of the limit. */
    slots = chunks_needed(chunk_room(top->slot_chunk, (const iron_u8 *)(const void *)iron_ir_frame_end(top)), bytes / 2u, IR_SLOT_CHUNK_BYTES,
                          limit);
    records = chunks_needed(chunk_room(top->record_chunk, (const iron_u8 *)(const void *)(top + 1)), bytes / 2u,
                            (iron_size)IR_RECORD_CHUNK_RECORDS * sizeof(iron_ir_frame_t), limit);
    return slots <= free_bytes && records <= free_bytes - slots;
}

/* The end of the records a record chunk holds. */
static iron_ir_frame_t *records_end(const ir_chunk_t *chunk)
{
    return (iron_ir_frame_t *)(void *)chunk->base + (iron_size)(chunk->end - chunk->base) / sizeof(iron_ir_frame_t);
}

static inline iron_ir_frame_t *place_record(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *below)
{
    ir_chunk_t *chunk = below ? below->record_chunk : NULL;
    iron_ir_frame_t *limit = NULL;
    iron_ir_frame_t *record;

    /* A filter's record_limit is not its chunk's (IR_FRAME_FILTER), so its limit comes from the chunk. */
    if (below) {
        limit = (below->flags & IR_FRAME_FILTER) != 0 ? records_end(chunk) : below->record_limit;
    }
    if (!below || below + 1 == limit) {
        chunk = next_chunk(thread, state, &state->record_chunks, chunk, sizeof(iron_ir_frame_t), (iron_size)IR_RECORD_CHUNK_RECORDS * sizeof(iron_ir_frame_t));
        record = (iron_ir_frame_t *)(void *)chunk->base;
        limit = records_end(chunk);
    } else {
        record = below + 1;
    }
    record->record_chunk = chunk;
    record->record_limit = limit;
    return record;
}

iron_ir_frame_t *iron_ir_place_record(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *below)
{
    return place_record(thread, state, below);
}

/* A record and a frame for ir above the record below (NULL: the bottom of the thread's stack). The frame starts at fp
 * when ir's frame fits in below's chunk from there, else at the start of the next chunk, where the arguments at args
 * (when not NULL) are copied: the copying call form of section 4.3. Above a filter's record the frame starts past the
 * frames the filter interrupts, and the arguments, in the filter region, are always copied (design 9.2). */
static iron_ir_frame_t *place_frame(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *below,
                                    iron_ir_slot_t *fp, const iron_ir_slot_t *args, struct iron_ir_method *ir)
{
    iron_bool filter = below && (below->flags & IR_FRAME_FILTER) != 0;
    iron_ir_slot_t *slot_limit = below ? below->slot_limit : NULL;
    ir_chunk_t *slot_chunk = below ? below->slot_chunk : NULL;
    iron_ir_frame_t *record;

    if (filter) {
        fp = iron_ir_frame_end(below);
    }
    if (!fp || (iron_size)(slot_limit - fp) < ir->frame_slots) {
        slot_chunk = next_chunk(thread, state, &state->slot_chunks, slot_chunk, (iron_size)ir->frame_slots * sizeof(iron_ir_slot_t),
                                IR_SLOT_CHUNK_BYTES);
        fp = (iron_ir_slot_t *)(void *)slot_chunk->base;
        slot_limit = (iron_ir_slot_t *)(void *)slot_chunk->end;
        if (args && ir->arg_slots != 0) {
            memcpy(fp, args, (iron_size)ir->arg_slots * sizeof(iron_ir_slot_t));
        }
    } else if (filter && args && ir->arg_slots != 0) {
        memcpy(fp, args, (iron_size)ir->arg_slots * sizeof(iron_ir_slot_t));
    }
    record = place_record(thread, state, below);
    record->ir = ir;
    record->fp = fp;
    record->pc = ir->code;
    record->caller = below;
    record->ret = NULL;
    record->slot_limit = slot_limit;
    record->slot_chunk = slot_chunk;
    record->flags = 0;
    return record;
}

/* Reads a tagged value as rep; IRON_FALSE for a value of another kind. A boxed number (the old interpreter's
 * value-type form) of type is read from its box. */
static iron_bool tagged_to_slot(iron_exec_context_t *ctx, const iron_stack_value_t *value, iron_runtime_type_t *type, iron_u8 rep,
                                iron_ir_slot_t *slot)
{
    iron_stack_value_t unboxed;
    iron_i64 integer;
    iron_f64 real;

    memset(slot, 0, sizeof(*slot));
    if (rep == IR_REP_REF) {
        slot->v.p = value->value.obj;
        return value->type == IRON_VAL_OBJ;
    }
    if (rep == IR_REP_BYREF) {
        /* IRON_VAL_PTR: an address with its owner (ldflda, ldelema), whose ptr member is the address. */
        slot->v.p = value->type == IRON_VAL_BYREF ? value->value.byref.ptr : value->value.interior.ptr;
        return value->type == IRON_VAL_BYREF || value->type == IRON_VAL_PTR;
    }
    if ((value->type == IRON_VAL_VALUETYPE || value->type == IRON_VAL_OBJ) && value->value.obj && type) {
        if (!iron_stack_value_load_from_storage(ctx, &unboxed, value->value.obj, type) || unboxed.type == IRON_VAL_VALUETYPE ||
            unboxed.type == IRON_VAL_OBJ) {
            return IRON_FALSE;
        }
        value = &unboxed;
    }
    switch (value->type) {
        case IRON_VAL_I32: integer = value->value.i32; real = (iron_f64)value->value.i32; break;
        case IRON_VAL_I64: integer = value->value.i64; real = (iron_f64)value->value.i64; break;
        case IRON_VAL_PTR: integer = (iron_i64)(intptr_t)value->value.ptr; real = 0.0; break;
        case IRON_VAL_F32: integer = 0; real = value->value.f32; break;
        case IRON_VAL_F64: integer = 0; real = value->value.f64; break;
        default: return IRON_FALSE;
    }
    switch (rep) {
        case IR_REP_I4: slot->v.i4 = ir_int_i4((uint64_t)integer); return value->type != IRON_VAL_F32 && value->type != IRON_VAL_F64;
        case IR_REP_I8: slot->v.i8 = integer; return value->type != IRON_VAL_F32 && value->type != IRON_VAL_F64;
        case IR_REP_R4: slot->v.r4 = (float)real; return value->type == IRON_VAL_F32 || value->type == IRON_VAL_F64;
        case IR_REP_R8: slot->v.r8 = real; return value->type == IRON_VAL_F32 || value->type == IRON_VAL_F64;
        default: return IRON_FALSE;
    }
}

/* The bytes of a value of value type in the old interpreter's tagged value: its box, or, for a value type of pointer
 * size, the pointer the old interpreter's ldtoken pushes for a runtime handle; NULL for any other tagged value. */
static const void *tagged_value_bytes(const iron_stack_value_t *value, const iron_runtime_type_t *type)
{
    if ((value->type == IRON_VAL_VALUETYPE || value->type == IRON_VAL_OBJ) && value->value.obj) {
        return value->value.obj;
    }
    return value->type == IRON_VAL_PTR && iron_type_storage_size(type) == sizeof(void *) ? (const void *)&value->value.ptr : NULL;
}

/* Reads a tagged value as rep into the slots from slot: a value type from tagged_value_bytes, anything else as
 * tagged_to_slot. */
static iron_bool tagged_to_slots(iron_exec_context_t *ctx, const iron_stack_value_t *value, iron_runtime_type_t *type, iron_u8 rep,
                                 iron_ir_slot_t *slot)
{
    const void *bytes;

    if (rep != IR_REP_VT) {
        return tagged_to_slot(ctx, value, type, rep, slot);
    }
    bytes = tagged_value_bytes(value, type);
    if (!bytes) {
        return IRON_FALSE;
    }
    memset(slot, 0, (iron_size)iron_ir_value_slots(type) * sizeof(iron_ir_slot_t));
    memcpy(slot, bytes, iron_type_storage_size(type));
    return IRON_TRUE;
}

/* The tagged value the old interpreter uses for a value of type held in slot as rep. */
static void slot_to_tagged(const iron_ir_slot_t *slot, const iron_runtime_type_t *type, iron_u8 rep, iron_stack_value_t *value)
{
    memset(value, 0, sizeof(*value));
    if (rep == IR_REP_REF) {
        value->type = IRON_VAL_OBJ;
        value->value.obj = slot->v.p;
        return;
    }
    if (rep == IR_REP_BYREF) {
        value->type = IRON_VAL_BYREF;
        value->value.byref.ptr = slot->v.p;
        return;
    }
    if (type && iron_ir_is_native_int(type->element_type)) {
        value->type = IRON_VAL_PTR;
        value->value.ptr = (void *)(intptr_t)(rep == IR_REP_I8 ? slot->v.i8 : slot->v.i4);
        return;
    }
    switch (rep) {
        case IR_REP_I4: value->type = IRON_VAL_I32; value->value.i32 = slot->v.i4; break;
        case IR_REP_I8: value->type = IRON_VAL_I64; value->value.i64 = slot->v.i8; break;
        case IR_REP_R4: value->type = IRON_VAL_F32; value->value.f32 = slot->v.r4; break;
        default: value->type = IRON_VAL_F64; value->value.f64 = slot->v.r8; break;
    }
}

enum {
    IR_CALL_DONE,                  /* the callee ran outside IronIR; its result is in place */
    IR_CALL_TRANSLATED,            /* site->ir is set: push a frame */
    IR_CALL_THREW
};

/* A call whose site has no IR yet: translates the callee, or calls it through the old interpreter's call path. For a
 * newobj, new_object is the object allocated (the callee's `this`) and args holds the other arguments. The arguments
 * stay in the caller's temporaries, listed by the call's stack shape, until they are tagged values on the evaluation
 * stack, which the GC scans. */
static int call_slow(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *record, iron_ir_call_site_t *site,
                     iron_ir_slot_t *args, void *new_object, iron_result_t *failure)
{
    iron_runtime_method_t *method = site->method;
    iron_eval_stack_t *stack = &thread->eval_stack;
    iron_u32 base = stack->size;
    iron_u32 index;
    iron_u32 first = 0;
    iron_u32 offset = 0;
    iron_u8 return_rep;
    iron_result_t result;

    state->top = record;
    if (!site->native) {
        site->ir = iron_ir_prepare(thread, method);
        if (site->ir) {
            return IR_CALL_TRANSLATED;
        }
        site->native = IRON_TRUE;
    }
    /* A virtual call's implementation may not have its signature loaded yet. */
    result = iron_method_load_signature(method);
    if (!IRON_RESULT_OK(result)) {
        *failure = result;
        return IR_CALL_THREW;
    }
    if (stack->capacity - stack->size < site->arg_count + 1u) {
        iron_fail_fast("Stack overflow.");
    }
    if (new_object) {
        memset(&stack->data[stack->size], 0, sizeof(stack->data[0]));
        stack->data[stack->size].type = IRON_VAL_OBJ;
        stack->data[stack->size++].value.obj = new_object;
        first = 1;
    }
    for (index = first; index < site->arg_count; index++) {
        /* The receiver is what the caller passed for the declared method: an object for a virtual call, even when the
         * implementation is a value type's method (the old interpreter unboxes it). */
        iron_runtime_method_t *declared = index == 0 && site->declared ? site->declared : method;
        iron_runtime_type_t *type = iron_ir_argument_type(declared, index);
        iron_u8 rep = (iron_u8)iron_ir_argument_rep(declared, index);

        /* The old interpreter holds a value type as a boxed copy. The copies made so far are on the evaluation stack
         * and the values still to copy in the caller's temporaries, both scanned by a collection. */
        if (rep == IR_REP_VT) {
            void *copy = iron_gc_alloc_copy(&thread->exec_ctx->gc, type, iron_type_storage_size(type), &args[offset]);

            if (!copy) {
                stack->size = base;
                *failure = IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Cannot copy a value type argument");
                (void)iron_throw_out_of_memory(thread);
                return IR_CALL_THREW;
            }
            memset(&stack->data[stack->size], 0, sizeof(stack->data[0]));
            stack->data[stack->size].type = IRON_VAL_VALUETYPE;
            stack->data[stack->size++].value.obj = copy;
            offset += iron_ir_value_slots(type);
        } else {
            slot_to_tagged(&args[offset], type, rep, &stack->data[stack->size++]);
            offset++;
        }
    }
    result = iron_exec_call(thread, method, site->arg_count);
    if (!IRON_RESULT_OK(result)) {
        stack->size = base;
        *failure = result;
        return IR_CALL_THREW;
    }
    if (!new_object && (return_rep = (iron_u8)iron_ir_type_rep(method->return_type)) != IR_REP_VOID) {
        iron_stack_value_t value;

        if (stack->size != base + 1u) {
            stack->size = base;
            (void)iron_throw_new(thread, "System.InvalidProgramException", "Common Language Runtime detected an invalid program.");
            return IR_CALL_THREW;
        }
        value = stack->data[--stack->size];
        if (!tagged_to_slots(thread->exec_ctx, &value, method->return_type, return_rep, &args[0])) {
            (void)iron_throw_new(thread, "System.InvalidProgramException", "Common Language Runtime detected an invalid program.");
            return IR_CALL_THREW;
        }
    }
    stack->size = base;
    return IR_CALL_DONE;
}

/* Runtime exceptions of the handlers besides those of ir_arith.h; the exception is created on the fault path. */
enum {
    IR_FAULT_NULL = IR_ARITH_OVERFLOW + 1,
    IR_FAULT_INDEX,
    IR_FAULT_ARRAY_TYPE,
    IR_FAULT_INVALID_PROGRAM,
    IR_FAULT_INVALID_CAST,
    IR_FAULT_OUT_OF_MEMORY,
    IR_FAULT_ARRAY_TOO_LONG
};

static void raise_fault(iron_thread_context_t *thread, int fault)
{
    switch (fault) {
        case IR_ARITH_DIVIDE_BY_ZERO: iron_throw_divide_by_zero(thread); break;
        case IR_ARITH_OVERFLOW: iron_throw_overflow(thread); break;
        case IR_FAULT_NULL: iron_throw_null_reference(thread); break;
        case IR_FAULT_INDEX: iron_throw_index_out_of_range(thread); break;
        case IR_FAULT_INVALID_CAST: iron_throw_invalid_cast(thread); break;
        case IR_FAULT_OUT_OF_MEMORY: (void)iron_throw_out_of_memory(thread); break;
        case IR_FAULT_ARRAY_TYPE:
            (void)iron_throw_new(thread, "System.ArrayTypeMismatchException", "Attempted to access an element as a type incompatible with the array.");
            break;
        case IR_FAULT_ARRAY_TOO_LONG:
            (void)iron_throw_new(thread, "System.OutOfMemoryException", "Array dimensions exceeded supported range.");
            break;
        default:
            (void)iron_throw_new(thread, "System.InvalidProgramException", "Common Language Runtime detected an invalid program.");
            break;
    }
}

/* The size of the elements a vector of element type stores, when ldelem and stelem of a primitive kind may access them
 * (numbers, enums over them, native ints and unmanaged pointers); 0 for any other element type. */
static iron_size primitive_element_size(const iron_runtime_type_t *element)
{
    switch (element->element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_I1: case IRON_TYPE_U1: return 1;
        case IRON_TYPE_CHAR: case IRON_TYPE_I2: case IRON_TYPE_U2: return 2;
        case IRON_TYPE_I4: case IRON_TYPE_U4: case IRON_TYPE_R4: return 4;
        case IRON_TYPE_I8: case IRON_TYPE_U8: case IRON_TYPE_R8: return 8;
        default: return iron_ir_is_native_int(element->element_type) ? sizeof(void *) : 0;
    }
}

/* The address of element index of the vector array for an access of size bytes (III.4.7, III.4.26), or NULL with
 * *fault set: null array, index outside the bounds (compared unsigned), an element type the access does not match
 * (a reference access needs reference elements and a primitive one primitive elements of its size, so no IL can read
 * a reference as a number or write a number over one), or for a reference store (value not NULL) an object the
 * element type does not admit (ArrayTypeMismatchException). A value that may be a runtime type descriptor has no
 * object header, so only a value known to be a heap object (heap_value) takes the exact-type shortcut. */
static inline void *vector_element(iron_exec_context_t *ctx, void *array, int32_t index, iron_size size, iron_bool reference, void *value,
                                   iron_bool heap_value, int *fault)
{
    iron_runtime_type_t *type;
    iron_runtime_type_t *element;

    if (!array) {
        *fault = IR_FAULT_NULL;
        return NULL;
    }
    type = iron_gc_get_type(array);
    element = type && type->kind == IRON_KIND_ARRAY && type->array_rank == 1 ? type->element : NULL;
    if (!element || (reference ? !iron_type_is_managed_reference(element) : primitive_element_size(element) != size)) {
        *fault = IR_FAULT_INVALID_PROGRAM;
        return NULL;
    }
    if ((uint32_t)index >= iron_array_length_inline(array)) {
        *fault = IR_FAULT_INDEX;
        return NULL;
    }
    if (value && !iron_type_is_well_known(element, IRON_WELL_KNOWN_OBJECT) && !(heap_value && iron_gc_get_type(value) == element) &&
        !iron_managed_reference_is_assignable(ctx->domain, value, element)) {
        *fault = IR_FAULT_ARRAY_TYPE;
        return NULL;
    }
    return (iron_u8 *)iron_vector_data_inline(array) + (iron_size)(uint32_t)index * size;
}

/* The address of the static field of a guarded access (LDSFLD_INIT_*, STSFLD_INIT_*) after running its type's
 * initializer when it is due (I.8.9.5); once the type is initialized the instruction becomes plain_op with the
 * address in its second unit. NULL with *failure set when the initializer threw. */
static void *static_guard(iron_thread_context_t *thread, iron_ir_unit_t *pc, iron_u32 plain_op, iron_result_t *failure)
{
    iron_runtime_field_t *field = (iron_runtime_field_t *)pc[1].u.p;
    iron_runtime_type_t *owner = field->declaring_type;
    void *address;

    if (iron_type_init_required(owner, IRON_TYPE_INIT_STATIC_FIELD)) {
        *failure = iron_type_init_static(owner, thread->exec_ctx);
        if (!IRON_RESULT_OK(*failure)) {
            return NULL;
        }
    }
    address = iron_field_get_address(field, NULL);
    if (!address) {
        *failure = IRON_ERROR(IRON_ERR_INVALID_STATE, "Static field without storage");
        return NULL;
    }
    /* The thread running the initializer passes the guard without it completing; only a finished initialization
     * removes the guard. */
    if (!iron_type_init_required(owner, IRON_TYPE_INIT_STATIC_FIELD)) {
        pc[1].u.p = address;
        pc->u.r.op = (uint16_t)plain_op;
    }
    return address;
}

/* The type-initializer trigger of a call of method (I.8.9.5). */
static iron_type_init_trigger_t call_trigger(const iron_runtime_method_t *method)
{
    if ((method->attrs & IRON_METHOD_STATIC) != 0) {
        return IRON_TYPE_INIT_STATIC_METHOD;
    }
    return method->kind == IRON_METHOD_CONSTRUCTOR ? IRON_TYPE_INIT_CONSTRUCTOR : IRON_TYPE_INIT_INSTANCE_METHOD;
}

/* Runs the initializer of type when trigger makes it due; IRON_FALSE when it threw (the guarded call instructions). */
static iron_bool run_type_guard(iron_thread_context_t *thread, iron_runtime_type_t *type, iron_type_init_trigger_t trigger,
                                iron_result_t *failure)
{
    if (iron_type_init_required(type, trigger)) {
        *failure = iron_type_init_static(type, thread->exec_ctx);
        return IRON_RESULT_OK(*failure);
    }
    return IRON_TRUE;
}

/* The receiver type changed at a virtual call: the implementation for it replaces the site's target. */
static void bind_virtual(iron_ir_call_site_t *site, iron_runtime_type_t *type)
{
    site->type = type;
    site->method = iron_exec_resolve_virtual(type, site->declared);
    site->ir = NULL;
    site->native = IRON_FALSE;
}

/* The slow path of castclass and isinst: whether object, of type, is assignable to the site's type (III.4.3, III.4.6),
 * remembered in the site unless the answer depends on the object itself (the array enumerator adapter of
 * iron_managed_reference_is_assignable). */
static iron_bool type_test(iron_exec_context_t *ctx, iron_ir_type_site_t *site, void *object, iron_runtime_type_t *type)
{
    iron_bool passed = type && iron_managed_reference_is_assignable(ctx->domain, object, site->type);

    if (type && !iron_type_is_well_known(type, IRON_WELL_KNOWN_ARRAY_ENUMERATOR)) {
        if (passed) {
            site->pass = type;
        } else {
            site->fail = type;
        }
    }
    return passed;
}

/* The type test of unbox and unbox.any (III.4.32, III.4.33): box holds a value of type, or of a type unboxing treats
 * as the same. */
static inline iron_bool unbox_matches(iron_exec_context_t *ctx, void *box, iron_runtime_type_t *type)
{
    iron_runtime_type_t *boxed = iron_managed_reference_get_type(ctx->domain, box);

    return boxed == type || iron_exec_unbox_compatible(boxed, type);
}

/* The type of a receiver or cast operand: from its header, or, when it may be a runtime type descriptor rather than a
 * heap object (IR_MAYBE_DESCRIPTOR), through iron_managed_reference_get_type. */
static inline iron_runtime_type_t *object_type(iron_exec_context_t *ctx, void *object, iron_u32 maybe_descriptor)
{
    return maybe_descriptor ? iron_managed_reference_get_type(ctx->domain, object) : iron_gc_get_type(object);
}

/* Reads a value of access kind from address into slot (unbox.any). */
static void load_access(iron_ir_slot_t *slot, const void *address, iron_u32 access)
{
    switch (access) {
#define IR_LOAD(kind, ctype, member)                                                                                   \
        case IR_ACCESS_##kind: {                                                                                       \
            ctype value_;                                                                                              \
                                                                                                                       \
            memcpy(&value_, address, sizeof(value_));                                                                  \
            slot->v.member = value_;                                                                                   \
            break;                                                                                                     \
        }
#define IR_STORE(kind, ctype, member, store)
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
        default:
            break;
    }
}

/* Writes slot as access kind to address (box). */
static void store_access(void *address, const iron_ir_slot_t *slot, iron_u32 access)
{
    switch (access) {
#define IR_LOAD(kind, ctype, member)
#define IR_STORE(kind, ctype, member, store)                                                                           \
        case IR_ACCESS_##kind: {                                                                                       \
            ctype value_ = (ctype)slot->v.member;                                                                      \
                                                                                                                       \
            store(NULL, address, value_);                                                                              \
            break;                                                                                                     \
        }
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
        default:
            break;
    }
}

/* Stores a native int (ldlen's result) into slot at the target's pointer width. */
static inline void set_native(iron_ir_slot_t *slot, iron_i64 value)
{
    if (sizeof(void *) == 8) {
        slot->v.i8 = value;
    } else {
        slot->v.i4 = (int32_t)value;
    }
}

#define S(index) (fp[(index)].v)
#define IR_A (pc->u.r.a)
#define IR_B (pc->u.r.b)
#define IR_C (pc->u.r.c)
/* Two dispatch modes from one handler text (design 12.1): token threading through a table of label addresses where
 * the configure check allows it, the switch otherwise (always built and tested: the nogoto preset). */
#if defined(IRON_HAVE_COMPUTED_GOTO)
#define IR_CASE(name) ir_label_##name:
#define IR_DISPATCH() IRON_GOTO_ADDRESS(ir_labels[pc->u.r.op])
#else
#define IR_CASE(name) case IR_OP_##name:
#define IR_DISPATCH() goto ir_dispatch
#endif
#define IR_NEXT(units) { pc += (units); IR_DISPATCH(); }
/* A safepoint (design 4.4): the frame's IR offset selects its stack shape, and the innermost record is where the
 * collector and a nested activation find the frame stack. */
#define IR_SAVE_PC()                                                                                                   \
    {                                                                                                                  \
        record->pc = pc;                                                                                               \
        state->top = record;                                                                                           \
    }
/* Every backward transfer polls (design 11.1): the budget counts polls, and at zero the execution lock is offered to
 * a waiting thread. */
#define IR_POLL()                                                                                                      \
    if (--budget == 0) {                                                                                               \
        budget = IRON_EXECUTION_QUANTUM;                                                                               \
        IR_SAVE_PC();                                                                                                  \
        iron_exec_yield_execution(thread);                                                                             \
    }
#define IR_JUMP(displacement)                                                                                          \
    {                                                                                                                  \
        int32_t jump_ = (displacement);                                                                                \
                                                                                                                       \
        pc += jump_;                                                                                                   \
        if (jump_ <= 0) {                                                                                              \
            IR_POLL();                                                                                                 \
        }                                                                                                              \
        IR_DISPATCH();                                                                                                 \
    }
#define IR_THROW(code)                                                                                                 \
    {                                                                                                                  \
        fault = (code);                                                                                                \
        goto ir_fault;                                                                                                 \
    }
/* The checks of unbox and unbox.any (III.4.32, III.4.33): NullReferenceException for a null box, InvalidCastException
 * naming both types when unbox_matches rejects it. */
#define IR_UNBOX_TEST(box, type)                                                                                       \
    {                                                                                                                  \
        if (!(box)) {                                                                                                  \
            IR_THROW(IR_FAULT_NULL);                                                                                   \
        }                                                                                                              \
        if (!unbox_matches(ctx, (box), (type))) {                                                                      \
            IR_SAVE_PC();                                                                                              \
            iron_throw_cast_failure(thread, iron_managed_reference_get_type(ctx->domain, (box)), (type));              \
            goto ir_exception;                                                                                         \
        }                                                                                                              \
    }

/* Runs from start, a record of the activation whose dispatches start at index base, with budget polls left, until the
 * activation returns or an exception leaves it; or, when the unwinder resumes a frame at a handler, returns with
 * state->top at that record and state->resume_budget set to the polls left, for run_activation to enter again, so no
 * dispatch follows the unwinder (design 9.1). */
static IRON_NOINLINE iron_result_t run(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *start, iron_u32 base,
                                        iron_u32 budget)
{
    iron_ir_frame_t *record = start;
    iron_ir_unit_t *pc = start->pc;
    iron_ir_slot_t *fp = start->fp;
    iron_exec_context_t *ctx = thread->exec_ctx;
    int fault = IR_ARITH_OK;
    iron_result_t failure = IRON_SUCCESS;
    iron_ir_call_site_t *site;
    struct iron_ir_method *callee;
    iron_ir_slot_t *args;
#if defined(IRON_HAVE_COMPUTED_GOTO)
    static void *const ir_labels[IR_OP_COUNT] = {
#define IR_LABEL(name) IRON_LABEL_ADDRESS(ir_label_##name),
#define IR_BINARY(name, member, helper) IR_LABEL(name)
#define IR_SHIFT(name, member, helper) IR_LABEL(name)
#define IR_BINARY_IMM(name, helper) IR_LABEL(name)
#define IR_CHECKED(name, member, helper) IR_LABEL(name)
#define IR_UNARY(name, dst, src, helper) IR_LABEL(name)
#define IR_CHECKED_UNARY(name, dst, src, helper) IR_LABEL(name)
#define IR_COMPARE(name, member, helper) IR_LABEL(name)
#define IR_BRANCH(name, member, helper) IR_LABEL(name)
#define IR_BRANCH_IMM(name, helper) IR_LABEL(name)
#define IR_BRANCH1(name, member, taken_if) IR_LABEL(name)
#define IR_LOAD(kind, ctype, member) IR_LABEL(LDFLD_##kind) IR_LABEL(LDSFLD_##kind) IR_LABEL(LDSFLD_INIT_##kind) IR_LABEL(LDELEM_##kind)
#define IR_STORE(kind, ctype, member, store) IR_LABEL(STFLD_##kind) IR_LABEL(STSFLD_##kind) IR_LABEL(STSFLD_INIT_##kind) IR_LABEL(STELEM_##kind)
#define IR_SPECIAL(name, units) IR_LABEL(name)
#include "ir_opcodes.def"
#undef IR_LABEL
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
    };

    IR_DISPATCH();
#else
ir_dispatch:
    switch ((iron_ir_opcode_t)pc->u.r.op) {
#endif
#define IR_BINARY(name, member, helper) IR_CASE(name) { S(IR_A).member = helper(S(IR_B).member, S(IR_C).member); IR_NEXT(1); }
#define IR_SHIFT(name, member, helper) IR_CASE(name) { S(IR_A).member = helper(S(IR_B).member, S(IR_C).i4); IR_NEXT(1); }
#define IR_BINARY_IMM(name, helper) IR_CASE(name) { S(IR_A).i4 = helper(S(IR_B).i4, ir_s16(IR_C)); IR_NEXT(1); }
#define IR_CHECKED(name, member, helper)                                                                               \
    IR_CASE(name) {                                                                                                    \
        int status_ = helper(S(IR_B).member, S(IR_C).member, &S(IR_A).member);                                         \
                                                                                                                       \
        if (status_ != IR_ARITH_OK) {                                                                                  \
            IR_THROW(status_);                                                                                         \
        }                                                                                                              \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_UNARY(name, dst, src, helper) IR_CASE(name) { S(IR_A).dst = helper(S(IR_B).src); IR_NEXT(1); }
#define IR_CHECKED_UNARY(name, dst, src, helper)                                                                       \
    IR_CASE(name) {                                                                                                    \
        if (helper(S(IR_B).src, &S(IR_A).dst) != IR_ARITH_OK) {                                                        \
            IR_THROW(IR_ARITH_OVERFLOW);                                                                               \
        }                                                                                                              \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_COMPARE(name, member, helper) IR_CASE(name) { S(IR_A).i4 = helper(S(IR_B).member, S(IR_C).member); IR_NEXT(1); }
#define IR_BRANCH(name, member, helper)                                                                                \
    IR_CASE(name) {                                                                                                    \
        if (helper(S(IR_A).member, S(IR_B).member)) {                                                                  \
            IR_JUMP(ir_s16(IR_C));                                                                                     \
        }                                                                                                              \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_BRANCH_IMM(name, helper)                                                                                    \
    IR_CASE(name) {                                                                                                    \
        if (helper(S(IR_A).i4, ir_s16(IR_B))) {                                                                        \
            IR_JUMP(ir_s16(IR_C));                                                                                     \
        }                                                                                                              \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_BRANCH1(name, member, taken_if)                                                                             \
    IR_CASE(name) {                                                                                                    \
        if ((S(IR_A).member != 0) == (taken_if)) {                                                                     \
            IR_JUMP(ir_s16(IR_C));                                                                                     \
        }                                                                                                              \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_LOAD(kind, ctype, member)                                                                                   \
    IR_CASE(LDFLD_##kind) {                                                                                            \
        const iron_u8 *object_ = (const iron_u8 *)S(IR_B).p;                                                           \
        ctype value_;                                                                                                  \
                                                                                                                       \
        if (!object_) {                                                                                                \
            IR_THROW(IR_FAULT_NULL);                                                                                   \
        }                                                                                                              \
        memcpy(&value_, object_ + IR_C, sizeof(value_));                                                               \
        S(IR_A).member = value_;                                                                                       \
        IR_NEXT(1);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(LDSFLD_##kind) {                                                                                           \
        ctype value_;                                                                                                  \
                                                                                                                       \
        memcpy(&value_, pc[1].u.p, sizeof(value_));                                                                    \
        S(IR_A).member = value_;                                                                                       \
        IR_NEXT(2);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(LDSFLD_INIT_##kind) {                                                                                      \
        const void *address_;                                                                                          \
        ctype value_;                                                                                                  \
                                                                                                                       \
        IR_SAVE_PC();                                                                                                  \
        address_ = static_guard(thread, pc, IR_OP_LDSFLD_##kind, &failure);                                            \
        if (!address_) {                                                                                               \
            goto ir_exception;                                                                                         \
        }                                                                                                              \
        memcpy(&value_, address_, sizeof(value_));                                                                     \
        S(IR_A).member = value_;                                                                                       \
        IR_NEXT(2);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(LDELEM_##kind) {                                                                                           \
        const void *element_ = vector_element(ctx, S(IR_B).p, S(IR_C).i4, sizeof(ctype), IR_ACCESS_##kind == IR_ACCESS_P, NULL, IRON_FALSE, \
                                             &fault);                                                                  \
        ctype value_;                                                                                                  \
                                                                                                                       \
        if (!element_) {                                                                                               \
            goto ir_fault;                                                                                             \
        }                                                                                                              \
        memcpy(&value_, element_, sizeof(value_));                                                                     \
        S(IR_A).member = value_;                                                                                       \
        IR_NEXT(1);                                                                                                    \
    }
#define IR_STORE(kind, ctype, member, store)                                                                           \
    IR_CASE(STFLD_##kind) {                                                                                            \
        iron_u8 *object_ = (iron_u8 *)S(IR_A).p;                                                                       \
        ctype value_ = (ctype)S(IR_B).member;                                                                          \
                                                                                                                       \
        if (!object_) {                                                                                                \
            IR_THROW(IR_FAULT_NULL);                                                                                   \
        }                                                                                                              \
        store(object_, object_ + IR_C, value_);                                                                        \
        IR_NEXT(1);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(STSFLD_##kind) {                                                                                           \
        ctype value_ = (ctype)S(IR_A).member;                                                                          \
                                                                                                                       \
        store(NULL, pc[1].u.p, value_);                                                                                \
        IR_NEXT(2);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(STSFLD_INIT_##kind) {                                                                                      \
        void *address_;                                                                                                \
        ctype value_;                                                                                                  \
                                                                                                                       \
        IR_SAVE_PC();                                                                                                  \
        address_ = static_guard(thread, pc, IR_OP_STSFLD_##kind, &failure);                                            \
        if (!address_) {                                                                                               \
            goto ir_exception;                                                                                         \
        }                                                                                                              \
        value_ = (ctype)S(IR_A).member;                                                                                \
        store(NULL, address_, value_);                                                                                 \
        IR_NEXT(2);                                                                                                    \
    }                                                                                                                  \
    IR_CASE(STELEM_##kind) {                                                                                           \
        iron_bool reference_ = IR_ACCESS_##kind == IR_ACCESS_REF;                                                      \
        void *element_ = vector_element(ctx, S(IR_A).p, S(IR_B).i4, sizeof(ctype), reference_, reference_ ? S(IR_C).p : NULL,     \
                                        IRON_FALSE, &fault);                                                           \
        ctype value_ = (ctype)S(IR_C).member;                                                                          \
                                                                                                                       \
        if (!element_) {                                                                                               \
            goto ir_fault;                                                                                             \
        }                                                                                                              \
        store(S(IR_A).p, element_, value_);                                                                            \
        IR_NEXT(1);                                                                                                    \
    }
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

        IR_CASE(MOV) {
            fp[IR_A] = fp[IR_B];
            IR_NEXT(1);
        }
        IR_CASE(LDC_I4) {
            S(IR_A).i4 = pc->u.ri.i;
            IR_NEXT(1);
        }
        IR_CASE(LDC_I8) {
            S(IR_A).i8 = pc[1].u.i8;
            IR_NEXT(2);
        }
        IR_CASE(LDC_R4) {
            S(IR_A).r4 = pc[1].u.r4;
            IR_NEXT(2);
        }
        IR_CASE(LDC_R8) {
            S(IR_A).r8 = pc[1].u.r8;
            IR_NEXT(2);
        }
        IR_CASE(LDNULL) {
            S(IR_A).p = NULL;
            IR_NEXT(1);
        }
        IR_CASE(LDSTR) {
            S(IR_A).p = pc[1].u.p;
            IR_NEXT(2);
        }
        IR_CASE(LDSTR_INIT) {
            void *literal = NULL;
            iron_result_t loaded;

            IR_SAVE_PC();
            loaded = iron_exec_load_literal(thread, record->ir->method, (iron_token_t)(uint32_t)pc->u.ri.i, &literal);
            if (!IRON_RESULT_OK(loaded)) {
                IR_THROW(loaded.error == IRON_ERR_OUT_OF_MEMORY ? IR_FAULT_OUT_OF_MEMORY : IR_FAULT_INVALID_PROGRAM);
            }
            /* Only an interned literal is kept alive by the intern table, and only it may be embedded in the code. */
            if (iron_exec_find_interned_string(ctx, literal) == literal) {
                pc[1].u.p = literal;
                pc->u.r.op = IR_OP_LDSTR;
            }
            S(pc->u.ri.a).p = literal;
            IR_NEXT(2);
        }
        IR_CASE(BR) {
            IR_JUMP(ir_s16(IR_C));
        }
        IR_CASE(SWITCH) {
            uint32_t index = (uint32_t)S(IR_A).i4;
            uint32_t count = (uint32_t)pc[1].u.i4;

            if (index < count) {
                IR_JUMP(pc[2u + index].u.i4);
            }
            IR_NEXT(2u + count);
        }
        IR_CASE(LDLEN) {
            if (!S(IR_B).p) {
                IR_THROW(IR_FAULT_NULL);
            }
            set_native(&fp[IR_A], (iron_i64)iron_array_length_inline(S(IR_B).p));
            IR_NEXT(1);
        }
        IR_CASE(NEWARR) {
            int32_t length = S(IR_B).i4;
            void *array;

            if (length < 0) {
                IR_THROW(IR_ARITH_OVERFLOW);
            }
            if ((uint32_t)length > IRON_ARRAY_MAX_LENGTH) {
                IR_THROW(IR_FAULT_ARRAY_TOO_LONG);
            }
            IR_SAVE_PC();
            array = iron_gc_alloc_array(ctx, (iron_runtime_type_t *)pc[1].u.p, (iron_u32)length);
            if (!array) {
                IR_THROW(IR_FAULT_OUT_OF_MEMORY);
            }
            S(IR_A).p = array;
            IR_NEXT(2);
        }
        IR_CASE(ISINST) {
            void *object = S(IR_B).p;

            if (object) {
                iron_ir_type_site_t *type_site = (iron_ir_type_site_t *)pc[1].u.p;
                iron_runtime_type_t *type = object_type(ctx, object, IR_C);

                if (type != type_site->pass) {
                    IR_SAVE_PC();
                    if (type == type_site->fail || !type_test(ctx, type_site, object, type)) {
                        object = NULL;
                    }
                }
            }
            S(IR_A).p = object;
            IR_NEXT(2);
        }
        IR_CASE(CASTCLASS) {
            void *object = S(IR_B).p;

            if (object) {
                iron_ir_type_site_t *type_site = (iron_ir_type_site_t *)pc[1].u.p;
                iron_runtime_type_t *type = object_type(ctx, object, IR_C);

                if (type != type_site->pass) {
                    IR_SAVE_PC();
                    if (type == type_site->fail || !type_test(ctx, type_site, object, type)) {
                        iron_throw_cast_failure(thread, type, type_site->type);
                        goto ir_exception;
                    }
                }
            }
            S(IR_A).p = object;
            IR_NEXT(2);
        }
        IR_CASE(BOX) {
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;
            void *box;

            IR_SAVE_PC();
            box = iron_gc_alloc(ctx, type);
            if (!box) {
                IR_THROW(IR_FAULT_OUT_OF_MEMORY);
            }
            store_access(box, &fp[IR_B], IR_C);
            S(IR_A).p = box;
            IR_NEXT(2);
        }
        IR_CASE(UNBOX_ANY) {
            void *box = S(IR_B).p;
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;

            IR_UNBOX_TEST(box, type);
            load_access(&fp[IR_A], box, IR_C);
            IR_NEXT(2);
        }
        IR_CASE(THROW) {
            void *exception = S(IR_A).p;

            if (!exception) {
                IR_THROW(IR_FAULT_NULL);
            }
            IR_SAVE_PC();
            iron_throw(thread, (iron_exception_t *)exception);
            goto ir_exception;
        }
        IR_CASE(LDA) {
            S(IR_A).p = &fp[IR_B];
            IR_NEXT(1);
        }
        IR_CASE(LDFLDA) {
            iron_u8 *base = (iron_u8 *)S(IR_B).p;

            if (!base) {
                IR_THROW(IR_FAULT_NULL);
            }
            S(IR_A).p = base + IR_C;
            IR_NEXT(1);
        }
        IR_CASE(LDSFLDA) {
            S(IR_A).p = pc[1].u.p;
            IR_NEXT(2);
        }
        IR_CASE(LDSFLDA_INIT) {
            void *address;

            IR_SAVE_PC();
            address = static_guard(thread, pc, IR_OP_LDSFLDA, &failure);
            if (!address) {
                goto ir_exception;
            }
            S(IR_A).p = address;
            IR_NEXT(2);
        }
        IR_CASE(LDELEMA) {
            void *array = S(IR_B).p;
            iron_runtime_type_t *expected = (iron_runtime_type_t *)pc[1].u.p;
            iron_runtime_type_t *type;
            const iron_array_payload_t *payload;

            if (!array) {
                IR_THROW(IR_FAULT_NULL);
            }
            type = iron_gc_get_type(array);
            if (!type || type->kind != IRON_KIND_ARRAY || type->array_rank != 1) {
                IR_THROW(IR_FAULT_INVALID_PROGRAM);
            }
            payload = (const iron_array_payload_t *)array;
            if ((uint32_t)S(IR_C).i4 >= payload->length) {
                IR_THROW(IR_FAULT_INDEX);
            }
            /* III.4.9: the element type must be the token's exactly when iron_exec_ldelema_exact_type gave one. */
            if (expected && type->element != expected) {
                IR_THROW(IR_FAULT_ARRAY_TYPE);
            }
            S(IR_A).p = (iron_u8 *)iron_vector_data_inline(array) + (iron_size)(uint32_t)S(IR_C).i4 * payload->element_size;
            IR_NEXT(2);
        }
        IR_CASE(STELEM_REF_HEAP) {
            void *value = S(IR_C).p;
            void *element = vector_element(ctx, S(IR_A).p, S(IR_B).i4, sizeof(void *), IRON_TRUE, value, IRON_TRUE, &fault);

            if (!element) {
                goto ir_fault;
            }
            IR_STORE_REF(S(IR_A).p, element, value);
            IR_NEXT(1);
        }
        IR_CASE(COPY) {
            memmove(&fp[IR_A], &fp[IR_B], (iron_size)IR_C * sizeof(iron_ir_slot_t));
            IR_NEXT(1);
        }
        IR_CASE(ZERO) {
            memset(&fp[IR_A], 0, (iron_size)IR_C * sizeof(iron_ir_slot_t));
            IR_NEXT(1);
        }
        IR_CASE(LDOBJ_VT) {
            const void *source = S(IR_B).p;

            if (!source) {
                IR_THROW(IR_FAULT_NULL);
            }
            iron_ir_copy_value(&fp[IR_A], source, IR_C);
            IR_NEXT(1);
        }
        IR_CASE(STOBJ_VT) {
            void *target = S(IR_A).p;

            if (!target) {
                IR_THROW(IR_FAULT_NULL);
            }
            IR_STORE_VALUE(target, &fp[IR_B], IR_C);
            IR_NEXT(1);
        }
        IR_CASE(INITOBJ) {
            void *target = S(IR_A).p;

            if (!target) {
                IR_THROW(IR_FAULT_NULL);
            }
            memset(target, 0, IR_C);
            IR_NEXT(1);
        }
        IR_CASE(BOX_VT) {
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;
            void *box;

            IR_SAVE_PC();
            box = iron_gc_alloc(ctx, type);
            if (!box) {
                IR_THROW(IR_FAULT_OUT_OF_MEMORY);
            }
            IR_STORE_VALUE(box, &fp[IR_B], IR_C);
            S(IR_A).p = box;
            IR_NEXT(2);
        }
        IR_CASE(BOX_PTR) {
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;
            const void *source = S(IR_B).p;
            void *box;

            if (!source) {
                IR_THROW(IR_FAULT_NULL);
            }
            /* The address stays in its temporary, listed by the stack shape, while the box is allocated; a Nullable<T>
             * is boxed as its T, and one without a value as null, which the call then dereferences (III.4.1). */
            IR_SAVE_PC();
            if (!iron_box_storage_value(ctx, type, source, &box)) {
                IR_THROW(IR_FAULT_OUT_OF_MEMORY);
            }
            if (!box) {
                IR_THROW(IR_FAULT_NULL);
            }
            S(IR_A).p = box;
            IR_NEXT(2);
        }
        IR_CASE(UNBOX_VT) {
            void *box = S(IR_B).p;
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;

            IR_UNBOX_TEST(box, type);
            iron_ir_copy_value(&fp[IR_A], box, IR_C);
            IR_NEXT(2);
        }
        IR_CASE(UNBOX) {
            void *box = S(IR_B).p;
            iron_runtime_type_t *type = (iron_runtime_type_t *)pc[1].u.p;

            IR_UNBOX_TEST(box, type);
            S(IR_A).p = box;
            IR_NEXT(2);
        }
        IR_CASE(CALL_INIT) {
            site = (iron_ir_call_site_t *)pc[1].u.p;
            IR_SAVE_PC();
            if (!run_type_guard(thread, site->method->declaring_type, call_trigger(site->method), &failure)) {
                goto ir_exception;
            }
            if (!iron_type_init_required(site->method->declaring_type, call_trigger(site->method))) {
                pc->u.r.op = IR_OP_CALL;
            }
            goto ir_call;
        }
        IR_CASE(CALLVIRT) {
            void *receiver = S(IR_A).p;

            site = (iron_ir_call_site_t *)pc[1].u.p;
            if (!receiver) {
                IR_THROW(IR_FAULT_NULL);
            }
            if ((IR_B & IR_CALL_VIRTUAL) != 0) {
                iron_runtime_type_t *type = object_type(ctx, receiver, IR_B & IR_MAYBE_DESCRIPTOR);

                if (!type) {
                    IR_THROW(IR_FAULT_INVALID_CAST);
                }
                if (type != site->type) {
                    IR_SAVE_PC();
                    bind_virtual(site, type);
                }
            }
            goto ir_call;
        }
        IR_CASE(CALL) {
            site = (iron_ir_call_site_t *)pc[1].u.p;
ir_call:
            callee = site->ir;
            args = fp + IR_A;
            record->pc = pc;
            if (!callee) {
                int status = call_slow(thread, state, record, site, args, NULL, &failure);

                if (status == IR_CALL_THREW) {
                    goto ir_exception;
                }
                if (status == IR_CALL_DONE) {
                    IR_NEXT(IR_CALL_UNITS);
                }
                callee = site->ir;
            }
            goto ir_enter;
        }
        IR_CASE(NEWOBJ_INIT) {
            site = (iron_ir_call_site_t *)pc[1].u.p;
            IR_SAVE_PC();
            if (!run_type_guard(thread, site->type, IRON_TYPE_INIT_CONSTRUCTOR, &failure)) {
                goto ir_exception;
            }
            if (!iron_type_init_required(site->type, IRON_TYPE_INIT_CONSTRUCTOR)) {
                pc->u.r.op = IR_OP_NEWOBJ;
            }
            goto ir_newobj;
        }
        IR_CASE(NEWOBJ) {
            void *object;

            site = (iron_ir_call_site_t *)pc[1].u.p;
ir_newobj:
            /* The constructor's arguments stay where the shape lists them until the object exists (design 4.4). */
            IR_SAVE_PC();
            object = iron_gc_alloc(ctx, site->type);
            if (!object) {
                IR_THROW(IR_FAULT_OUT_OF_MEMORY);
            }
            S(IR_B).p = object;
            callee = site->ir;
            if (!callee) {
                int status = call_slow(thread, state, record, site, fp + IR_A, object, &failure);

                if (status == IR_CALL_THREW) {
                    goto ir_exception;
                }
                if (status == IR_CALL_DONE) {
                    IR_NEXT(IR_CALL_UNITS);
                }
                callee = site->ir;
            }
            /* The frame reserves the slot above the deepest stack for this move (design 7.1). */
            memmove(fp + IR_A + 1, fp + IR_A, (iron_size)(site->arg_slots - 1u) * sizeof(iron_ir_slot_t));
            S(IR_A).p = object;
            args = fp + IR_A;
ir_enter:
            {
                iron_ir_frame_t *next;

                /* place_frame inlined for the common case: the callee's frame and record fit the current chunks. The record
                 * test comes first: a filter's record fails it, and its slot_limit may lie in another chunk than args. */
                if (record + 1 == record->record_limit || (iron_size)(record->slot_limit - args) < callee->frame_slots) {
                    next = place_frame(thread, state, record, args, args, callee);
                } else {
                    next = record + 1;
                    next->ir = callee;
                    next->fp = args;
                    next->caller = record;
                    next->slot_limit = record->slot_limit;
                    next->record_limit = record->record_limit;
                    next->slot_chunk = record->slot_chunk;
                    next->record_chunk = record->record_chunk;
                    next->flags = 0;
                }
                next->ret = args;
                record = next;
                fp = next->fp;
                if (callee->local_slots != 0) {
                    memset(fp + callee->arg_slots, 0, (iron_size)callee->local_slots * sizeof(iron_ir_slot_t));
                }
                pc = callee->code;
                IR_POLL();
                IR_DISPATCH();
            }
        }
        IR_CASE(RET) {
            *record->ret = fp[IR_A];
            goto ir_return;
        }
        IR_CASE(RET_VOID) {
            goto ir_return;
        }
        IR_CASE(RET_VT) {
            IR_STORE_VALUE(record->ret, &fp[IR_A], IR_C);
            goto ir_return;
        }
        IR_CASE(CALLFINALLY) {
            S(IR_A).p = pc + 1;
            IR_JUMP(ir_s16(IR_C));
        }
        IR_CASE(ENDFINALLY) {
            iron_ir_unit_t *next = (iron_ir_unit_t *)S(IR_A).p;

            if (next) {
                pc = next;
                IR_DISPATCH();
            }
            /* Entered by pass 2 of the innermost dispatch, which the activation started (no other code reaches a
             * finally or fault handler without CALLFINALLY). */
            if (state->dispatch_count == base) {
                IR_THROW(IR_FAULT_INVALID_PROGRAM);
            }
            goto ir_unwind;
        }
        IR_CASE(RETHROW) {
            IR_SAVE_PC();
            iron_throw(thread, (iron_exception_t *)S(IR_A).p);
            thread->exception_state.is_rethrow = IRON_TRUE;
            goto ir_exception;
        }
#if !defined(IRON_HAVE_COMPUTED_GOTO)
        case IR_OP_COUNT:
        default:
            break;
    }
    iron_fail_fast("IronIR: undefined instruction");
#endif

ir_return:
    /* Every dispatch the activation started has ended: a handler took it, or it left the activation. */
    if ((record->flags & IR_FRAME_ENTRY) != 0) {
        return IRON_SUCCESS;
    }
    record = record->caller;
    fp = record->fp;
    pc = record->pc + IR_CALL_UNITS;
    IR_DISPATCH();

ir_fault:
    /* Creating the exception allocates, and a collection's finalizers run above this frame. */
    IR_SAVE_PC();
    raise_fault(thread, fault);
ir_exception:
    {
        iron_exception_t *exception = thread->exception_state.current_exception;

        record->pc = pc;
        state->top = record;
        /* A failure that raised no exception (an internal error of a call out of IronIR) is reported as the old
         * interpreter reports it, so a handler can catch it; only failing to create that exception is returned. */
        if (!exception) {
            if (ctx->gc.allocation_failed) {
                (void)iron_throw_out_of_memory(thread);
            } else {
                (void)iron_throw_new(thread, "System.InvalidProgramException", "Common Language Runtime detected an invalid program.");
            }
            exception = thread->exception_state.current_exception;
            if (!exception) {
                state->dispatch_count = base;
                return IRON_RESULT_OK(failure) ? IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Cannot create the exception") : failure;
            }
        }
        /* The exception lives in its dispatch until a handler takes it or it leaves the activation. */
        thread->exception_state.current_exception = NULL;
        iron_ir_dispatch_begin(thread, state, record, exception);
    }
ir_unwind:
    record = iron_ir_unwind(thread, state, base);
    if (!record) {
        state->dispatch_count = base;
        return IRON_ERROR(IRON_ERR_EXCEPTION, "Unhandled exception");
    }
    state->top = record;
    state->resume_budget = budget;
    return IRON_SUCCESS;
}

/* iron_ir_run, inlined into iron_ir_execute, the path of every activation. */
static inline iron_result_t run_activation(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *entry)
{
    /* The dispatches this activation starts; those below belong to its callers. */
    const iron_u32 base = state->dispatch_count;
    iron_result_t status = run(thread, state, entry, base, IRON_EXECUTION_QUANTUM);

    while (state->resume_budget != 0) {
        iron_u32 budget = state->resume_budget;

        state->resume_budget = 0;
        status = run(thread, state, state->top, base, budget);
    }
    return status;
}

iron_result_t iron_ir_run(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *entry)
{
    return run_activation(thread, state, entry);
}

iron_bool iron_ir_arguments_supported(const struct iron_ir_method *ir, const iron_stack_value_t *args, iron_u32 arg_count)
{
    iron_u32 index;

    if (arg_count != ir->arg_count || (arg_count != 0 && !args)) {
        return IRON_FALSE;
    }
    for (index = 0; index < arg_count; index++) {
        iron_value_type_t type = args[index].type;

        switch (ir->arg_reps[index]) {
            case IR_REP_VT:
                if (!tagged_value_bytes(&args[index], iron_ir_argument_type(ir->method, index))) {
                    return IRON_FALSE;
                }
                break;
            case IR_REP_REF:
                if (type != IRON_VAL_OBJ) {
                    return IRON_FALSE;
                }
                break;
            case IR_REP_BYREF:
                if (type != IRON_VAL_BYREF && type != IRON_VAL_PTR) {
                    return IRON_FALSE;
                }
                break;
            case IR_REP_R4: case IR_REP_R8:
                if (type != IRON_VAL_F32 && type != IRON_VAL_F64) {
                    return IRON_FALSE;
                }
                break;
            default:
                if (type != IRON_VAL_I32 && type != IRON_VAL_I64 && type != IRON_VAL_PTR) {
                    return IRON_FALSE;
                }
                break;
        }
    }
    return IRON_TRUE;
}

iron_result_t iron_ir_execute(iron_thread_context_t *thread, struct iron_ir_method *ir, const iron_stack_value_t *args,
                              iron_u32 arg_count, iron_stack_value_t *result)
{
    struct iron_ir_thread *state = thread_state(thread);
    iron_ir_frame_t *below;
    iron_ir_frame_t *entry;
    struct iron_stack_frame *outer_entry_frame;
    iron_ir_slot_t value;
    iron_result_t status;
    iron_u32 index;

    if (!state) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Cannot allocate the IronIR thread state");
    }
    below = state->top;
    entry = place_frame(thread, state, below, below ? iron_ir_frame_end(below) : NULL, NULL, ir);
    for (index = 0; index < arg_count; index++) {
        if (!tagged_to_slots(thread->exec_ctx, &args[index], iron_ir_argument_type(ir->method, index), ir->arg_reps[index],
                             &entry->fp[ir->arg_offsets[index]])) {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Argument of a kind the method does not take");
        }
    }
    if (ir->local_slots != 0) {
        memset(entry->fp + ir->arg_slots, 0, (iron_size)ir->local_slots * sizeof(iron_ir_slot_t));
    }
    memset(&value, 0, sizeof(value));
    entry->ret = &value;
    entry->flags = IR_FRAME_ENTRY;
    entry->old_frame = thread->current_frame;
    if (ir->return_rep == IR_REP_VT) {
        /* A value type is returned into a box the old interpreter takes as its value: allocated before the method runs,
         * with the frame enumerated from its entry (the arguments are in it now), and kept on the evaluation stack. */
        iron_runtime_type_t *type = ir->method->return_type;
        void *box;

        if (thread->eval_stack.size >= thread->eval_stack.capacity) {
            iron_fail_fast("Stack overflow.");
        }
        entry->pc = ir->code;
        state->top = entry;
        box = iron_gc_alloc_object(&thread->exec_ctx->gc, type, iron_type_storage_size(type));
        state->top = below;
        if (!box) {
            return iron_throw_out_of_memory(thread) == IRON_INTERP_EXCEPTION ? IRON_ERROR(IRON_ERR_EXCEPTION, "Unhandled exception")
                                                                           : IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Cannot allocate the return value");
        }
        memset(&thread->eval_stack.data[thread->eval_stack.size], 0, sizeof(thread->eval_stack.data[0]));
        thread->eval_stack.data[thread->eval_stack.size].type = IRON_VAL_VALUETYPE;
        thread->eval_stack.data[thread->eval_stack.size++].value.obj = box;
        entry->ret = (iron_ir_slot_t *)box;
    }
    outer_entry_frame = thread->ir_entry_frame;
    thread->ir_entry_frame = thread->current_frame;
    status = run_activation(thread, state, entry);
    thread->ir_entry_frame = outer_entry_frame;
    state->top = below;
    if (ir->return_rep == IR_REP_VT) {
        iron_stack_value_t box = thread->eval_stack.data[--thread->eval_stack.size];

        if (IRON_RESULT_OK(status) && result) {
            *result = box;
        }
        return status;
    }
    if (IRON_RESULT_OK(status) && result && ir->return_rep != IR_REP_VOID) {
        slot_to_tagged(&value, ir->method->return_type, ir->return_rep, result);
    }
    return status;
}

iron_runtime_method_t *iron_exec_frame_method(iron_thread_context_t *thread, iron_u32 depth)
{
    const iron_ir_frame_t *record = thread->ir ? thread->ir->top : NULL;
    iron_stack_frame_t *old = thread->current_frame;

    for (;;) {
        const iron_ir_frame_t *entry = record;

        /* Old frames newer than the innermost IronIR activation were called from it; they end at the frame that was
         * innermost when the activation started. */
        while (entry && (entry->flags & IR_FRAME_ENTRY) == 0) {
            entry = entry->caller;
        }
        for (; old && (!entry || old != entry->old_frame); old = old->prev) {
            if (depth-- == 0) {
                return old->method;
            }
        }
        if (!record) {
            return NULL;
        }
        for (;;) {
            const iron_ir_frame_t *current = record;

            if (depth-- == 0) {
                return current->ir->method;
            }
            record = current->caller;
            if ((current->flags & IR_FRAME_ENTRY) != 0) {
                break;
            }
        }
    }
}

struct iron_ir_method *iron_ir_prepare(iron_thread_context_t *thread, iron_runtime_method_t *method)
{
    struct iron_ir_method *ir = method->ir;
    const char *reason = NULL;

    if (thread->exec_ctx->engine != IRON_EXEC_ENGINE_IR || ir == &g_ir_translating || ir == &g_ir_unsupported) {
        return NULL;
    }
    if (ir) {
        return ir;
    }
    if (method->is_internal_call || (method->impl_attrs & IRON_IMPL_CODE_TYPE_MASK) != IRON_IMPL_IL ||
        (method->attrs & IRON_METHOD_ABSTRACT) != 0 || !IRON_RESULT_OK(iron_method_load_body(method)) || !method->body ||
        !method->body->code) {
        method->ir = &g_ir_unsupported;
        return NULL;
    }
    /* Translation can reach managed code only through a collection's finalizers; a request for this method meanwhile
     * runs it on the old interpreter (design section 3). */
    method->ir = &g_ir_translating;
    ir = iron_ir_translate(thread, method, &reason);
    method->ir = ir ? ir : &g_ir_unsupported;
    if (!ir) {
        IRON_TRACE_EXEC("IronIR does not run %s::%s: %s", method->declaring_type && method->declaring_type->name ? method->declaring_type->name : "?",
                        method->name ? method->name : "?", reason ? reason : "?");
    }
    return ir;
}

iron_bool iron_ir_try_translate(iron_thread_context_t *thread, iron_runtime_method_t *method, const char **reason)
{
    struct iron_ir_method *ir = iron_ir_translate(thread, method, reason);
    iron_ir_block_t memory;

    if (!ir) {
        return IRON_FALSE;
    }
    memory = ir->memory;
    iron_ir_block_free(ir->allocator, &memory);
    return IRON_TRUE;
}

void iron_ir_release_method(iron_runtime_method_t *method)
{
    struct iron_ir_method *ir = method->ir;

    method->ir = NULL;
    if (ir && ir != &g_ir_translating && ir != &g_ir_unsupported) {
        iron_ir_block_t memory = ir->memory;

        iron_ir_block_free(ir->allocator, &memory);
    }
}
