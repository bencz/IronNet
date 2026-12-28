/*
 * IronNet CLR Interpreter
 * ir_eh.c - The two-pass exception dispatch of IronIR (docs/design/ironir.md, section 9; ECMA-335 I.12.4.2.5)
 *
 * When an exception reaches a translated frame, pass 1 walks the frame records from that frame through its callers to
 * the activation's entry, testing the clauses whose try block holds each frame's IR offset in table order: a catch by
 * the exception's type, a filter by running it. Filters run while every frame above theirs is still on the stack, as
 * an activation of their own (iron_ir_run) whose RET is the endfilter. Pass 2 then walks the same frames again and
 * runs their finally and fault handlers innermost first, in the loop itself: the unwinder resumes the frame at the
 * handler with a null return address in the clause's slot, and the handler's endfinally comes back here. When it
 * reaches the handler pass 1 found, the frame resumes there with the exception; when pass 1 found none, the exception
 * leaves the activation, whose native caller (the old interpreter, an internal call) takes it over.
 *
 * Dispatches nest: a finally handler run by pass 2 or a filter can throw and catch again. Their state is a stack in
 * the thread's IronIR state, whose exceptions are GC roots. A dispatch that leaves a finally handler run by another
 * dispatch abandons that one, and the exception it carried is lost, as on .NET.
 */

#include "ir_internal.h"
#include "../exec_internal.h"
#include "iron/compiler.h"
#include "iron/debug.h"
#include <string.h>

static iron_u32 push_dispatch(struct iron_ir_thread *state)
{
    if (state->dispatch_count == state->dispatch_capacity) {
        iron_u32 capacity = state->dispatch_capacity ? state->dispatch_capacity * 2u : 8u;
        iron_ir_dispatch_t *grown = capacity > state->dispatch_capacity ? (iron_ir_dispatch_t *)iron_alloc(state->allocator, (iron_size)capacity * sizeof(*grown))
                                                                       : NULL;

        if (!grown) {
            iron_fail_fast("Out of memory.");
        }
        if (state->dispatches) {
            memcpy(grown, state->dispatches, (iron_size)state->dispatch_count * sizeof(*grown));
            iron_free(state->allocator, state->dispatches, (iron_size)state->dispatch_capacity * sizeof(*grown));
        }
        state->dispatches = grown;
        state->dispatch_capacity = capacity;
    }
    memset(&state->dispatches[state->dispatch_count], 0, sizeof(state->dispatches[0]));
    return state->dispatch_count++;
}

void iron_ir_dispatch_release(struct iron_ir_thread *state)
{
    if (state->dispatches) {
        iron_free(state->allocator, state->dispatches, (iron_size)state->dispatch_capacity * sizeof(state->dispatches[0]));
    }
    state->dispatches = NULL;
    state->dispatch_count = 0;
    state->dispatch_capacity = 0;
}

static iron_bool in_units(iron_u32 unit, iron_u32 start, iron_u32 end)
{
    return unit >= start && unit < end;
}

/* Runs the filter of clause, in frame, for the exception of dispatch index while top is the innermost record
 * (I.12.4.2.5, design 9.2). An exception that leaves the filter is swallowed and counts as a rejection (III.3.34);
 * any nonzero result accepts, as the old interpreter does. */
static iron_bool run_filter(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *frame, const iron_ir_clause_t *clause,
                            iron_u32 index, iron_ir_frame_t *top)
{
    struct iron_ir_method *ir = frame->ir;
    iron_ir_frame_t *filter;
    iron_ir_slot_t result;
    iron_result_t status;

    iron_exec_check_native_stack(thread);
    filter = iron_ir_place_record(thread, state, top);
    filter->ir = ir;
    filter->fp = frame->fp;
    filter->pc = ir->code + clause->filter_start;
    filter->caller = top;
    filter->ret = &result;
    filter->slot_chunk = top->slot_chunk;
    filter->slot_limit = top->slot_limit;
    filter->record_limit = filter + 1;
    filter->old_frame = thread->current_frame;
    filter->flags = IR_FRAME_ENTRY | IR_FRAME_FILTER;
    memset(&result, 0, sizeof(result));
    frame->fp[ir->filter_slot].v.p = state->dispatches[index].exception;
    status = iron_ir_run(thread, state, filter);
    state->top = top;
    if (!IRON_RESULT_OK(status)) {
        thread->exception_state.current_exception = NULL;
        return IRON_FALSE;
    }
    return result.v.i4 != 0;
}

IRON_NOINLINE void iron_ir_dispatch_begin(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_ir_frame_t *throwing, void *exception)
{
    iron_u32 index = push_dispatch(state);
    iron_ir_frame_t *frame;

    state->dispatches[index].exception = exception;
    state->dispatches[index].frame = throwing;
    state->dispatches[index].offset = (iron_u32)(throwing->pc - throwing->ir->code);
    /* No clause of a filter's own frame applies to its code: an exception does not leave a filter (III.3.34). */
    for (frame = throwing; (frame->flags & IR_FRAME_FILTER) == 0; frame = frame->caller) {
        const struct iron_ir_method *ir = frame->ir;
        iron_u32 offset = (iron_u32)(frame->pc - ir->code);
        iron_u32 clause_index;

        for (clause_index = 0; clause_index < ir->clause_count; clause_index++) {
            const iron_ir_clause_t *clause = &ir->clauses[clause_index];
            iron_bool handles;

            if (!in_units(offset, clause->try_start, clause->try_end)) {
                continue;
            }
            if (clause->kind == IRON_EX_CLAUSE_EXCEPTION) {
                handles = iron_managed_reference_is_assignable(thread->exec_ctx->domain, state->dispatches[index].exception, clause->catch_type);
            } else if (clause->kind == IRON_EX_CLAUSE_FILTER) {
                handles = run_filter(thread, state, frame, clause, index, throwing);
            } else {
                handles = IRON_FALSE;
            }
            if (handles) {
                state->dispatches[index].target = frame;
                state->dispatches[index].handler = clause;
                return;
            }
        }
        if ((frame->flags & IR_FRAME_ENTRY) != 0) {
            return;
        }
    }
}

/* The innermost dispatch is about to leave frame (popping) or to resume it at unit: the dispatches of this activation
 * (from base) suspended in a finally or fault handler of frame that this leaves are abandoned (design 9.3). They lie
 * directly below the innermost one, the latest first, because each started inside the handler the one below it runs. */
static void abandon(struct iron_ir_thread *state, iron_u32 base, const iron_ir_frame_t *frame, iron_bool popping, iron_u32 unit)
{
    while (state->dispatch_count >= base + 2u) {
        iron_ir_dispatch_t *below = &state->dispatches[state->dispatch_count - 2u];

        if (below->frame != frame || !below->running ||
            (!popping && in_units(unit, below->running->handler_start, below->running->handler_end))) {
            return;
        }
        *below = state->dispatches[state->dispatch_count - 1u];
        state->dispatch_count--;
    }
}

IRON_NOINLINE iron_ir_frame_t *iron_ir_unwind(iron_thread_context_t *thread, struct iron_ir_thread *state, iron_u32 base)
{
    for (;;) {
        iron_ir_dispatch_t *dispatch = &state->dispatches[state->dispatch_count - 1u];
        iron_ir_frame_t *frame = dispatch->frame;
        struct iron_ir_method *ir = frame->ir;

        /* A filter's activation runs none of its frame's handlers: that frame is still in pass 1 of another dispatch. */
        while ((frame->flags & IR_FRAME_FILTER) == 0 && dispatch->next < ir->clause_count) {
            const iron_ir_clause_t *clause = &ir->clauses[dispatch->next++];

            if (frame == dispatch->target && clause == dispatch->handler) {
                void *exception = dispatch->exception;

                abandon(state, base, frame, IRON_FALSE, clause->handler_start);
                state->dispatch_count--;
                frame->fp[clause->slot].v.p = exception;
                frame->fp[ir->handler_slot].v.p = exception;
                frame->pc = ir->code + clause->handler_start;
                return frame;
            }
            if ((clause->kind == IRON_EX_CLAUSE_FINALLY || clause->kind == IRON_EX_CLAUSE_FAULT) &&
                in_units(dispatch->offset, clause->try_start, clause->try_end)) {
                dispatch->running = clause;
                abandon(state, base, frame, IRON_FALSE, clause->handler_start);
                frame->fp[clause->slot].v.p = NULL;
                frame->pc = ir->code + clause->handler_start;
                return frame;
            }
        }
        abandon(state, base, frame, IRON_TRUE, 0);
        dispatch = &state->dispatches[state->dispatch_count - 1u];
        if ((frame->flags & IR_FRAME_ENTRY) != 0) {
            thread->exception_state.current_exception = (iron_exception_t *)dispatch->exception;
            state->dispatch_count--;
            return NULL;
        }
        dispatch->frame = frame->caller;
        dispatch->offset = (iron_u32)(frame->caller->pc - frame->caller->ir->code);
        dispatch->next = 0;
        dispatch->running = NULL;
    }
}
