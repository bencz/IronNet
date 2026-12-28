/*
 * IronNet CLR Interpreter
 * ir_gcmap.c - The GC roots of IronIR frames (docs/design/ironir.md, section 4.4)
 *
 * The collector asks for the roots of each thread; the frame records of every activation are linked from the
 * innermost one (iron_ir_thread::top, kept at every exit of the loop to native code). Each frame contributes the
 * argument, local and hidden slots of its method's frame descriptor, and the temporaries of the stack shape at the IR
 * offset saved in its record: object references through the visitor's reference callback, managed pointers through
 * its interior callback, except those into the frame stack itself, and value types with references through its value
 * callback. While a frame calls another translated method,
 * the arguments it passed belong to the callee's frame, whose descriptor covers them, so the caller lists only the
 * temporaries below them. A filter's record shares the frame of its method, whose own record lies further down and
 * reports the frame descriptor, so it reports only the temporaries of the filter's code. The exceptions of the
 * thread's dispatches in progress are roots too.
 */

#include "ir_internal.h"
#include "../exec_internal.h"

const iron_ir_shape_t *iron_ir_find_shape(const struct iron_ir_method *ir, iron_u32 unit)
{
    iron_u32 low = 0;
    iron_u32 high = ir->shape_count;

    while (low < high) {
        iron_u32 middle = low + (high - low) / 2u;

        if (ir->shapes[middle].unit < unit) {
            low = middle + 1u;
        } else {
            high = middle;
        }
    }
    return low < ir->shape_count && ir->shapes[low].unit == unit ? &ir->shapes[low] : NULL;
}

/* Whether address lies in one of thread's slot chunks: a managed pointer to a frame slot needs no object. */
static iron_bool in_frame_stack(const struct iron_ir_thread *state, const void *address)
{
    const struct iron_ir_chunk *chunk;

    for (chunk = state->slot_chunks; chunk; chunk = chunk->next) {
        if ((const iron_u8 *)address >= chunk->base && (const iron_u8 *)address < chunk->end) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Reports the managed pointer in slot, unless it is null or points into the frame stack. */
static void visit_interior(const struct iron_ir_thread *state, const iron_gc_root_visitor_t *visitor, const iron_ir_slot_t *slot)
{
    if (slot->v.p && !in_frame_stack(state, slot->v.p)) {
        visitor->interior(visitor->context, slot->v.p);
    }
}

void iron_ir_enumerate_roots(iron_thread_context_t *thread, const iron_gc_root_visitor_t *visitor)
{
    const struct iron_ir_thread *state = thread->ir;
    const iron_ir_frame_t *callee = NULL;
    const iron_ir_frame_t *record;
    iron_u32 index;

    if (!state) {
        return;
    }
    for (index = 0; index < state->dispatch_count; index++) {
        visitor->reference(visitor->context, &state->dispatches[index].exception);
    }
    for (record = state->top; record; callee = record, record = record->caller) {
        const struct iron_ir_method *ir = record->ir;
        const iron_ir_shape_t *shape = iron_ir_find_shape(ir, (iron_u32)(record->pc - ir->code));
        iron_u32 limit = UINT32_MAX;

        if ((record->flags & IR_FRAME_FILTER) == 0) {
            for (index = 0; index < ir->ref_home_count; index++) {
                visitor->reference(visitor->context, &record->fp[ir->ref_homes[index]].v.p);
            }
            for (index = 0; index < ir->byref_home_count; index++) {
                visit_interior(state, visitor, &record->fp[ir->byref_homes[index]]);
            }
            for (index = 0; index < ir->value_home_count; index++) {
                visitor->value(visitor->context, &record->fp[ir->value_homes[index].slot], ir->value_homes[index].type);
            }
        }
        if (!shape) {
            continue;
        }
        /* A nested activation (IR_FRAME_ENTRY) above a call has not taken the arguments: they are still this frame's. */
        if (callee && (callee->flags & IR_FRAME_ENTRY) == 0 && iron_ir_is_call(record->pc->u.r.op)) {
            limit = record->pc->u.r.a;
        }
        for (index = 0; index < shape->count + shape->byref_count; index++) {
            iron_u32 slot = ir->shape_slots[shape->first + index];

            if (slot >= limit) {
                continue;
            }
            if (index < shape->count) {
                visitor->reference(visitor->context, &record->fp[slot].v.p);
            } else {
                visit_interior(state, visitor, &record->fp[slot]);
            }
        }
        for (index = 0; index < shape->value_count; index++) {
            const iron_ir_value_home_t *value = &ir->shape_values[shape->value_first + index];

            if (value->slot < limit) {
                visitor->value(visitor->context, &record->fp[value->slot], value->type);
            }
        }
    }
}
