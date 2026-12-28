/*
 * IronNet CLR Interpreter
 * exec_method.c - Method execution entry: frame setup and the interpreter loop driver
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "exec_internal.h"
#include "ir/ir_internal.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

/* Parses the IL body of a method on its first execution. */
static void load_method_body_lazily(iron_exec_context_t *ctx, iron_runtime_method_t *method)
{
    if (!method->body) {
        /* Try to load method body from assembly */
        if (method->token != 0) {
            iron_assembly_t *assembly = NULL;
            iron_method_def_row_t row;
            iron_result_t res;
            
            /* Find assembly from declaring type's module or search loaded assemblies */
            if (method->declaring_type && method->declaring_type->module &&
                method->declaring_type->module->assembly) {
                assembly = method->declaring_type->module->assembly;
            } else if (ctx->domain && ctx->domain->assembly_count > 0) {
                /* Try to find assembly that contains this method */
                iron_u32 i;
                for (i = 0; i < ctx->domain->assembly_count; i++) {
                    if (ctx->domain->assemblies[i]->methods == NULL) continue;
                    /* Check if method belongs to this assembly */
                    if (method >= ctx->domain->assemblies[i]->methods &&
                        method < ctx->domain->assemblies[i]->methods + 
                                 ctx->domain->assemblies[i]->method_count) {
                        assembly = ctx->domain->assemblies[i];
                        break;
                    }
                }
            }
            
            if (assembly) {
                res = iron_metadata_read_row(&assembly->metadata, method->token, &row);
                if (IRON_RESULT_OK(res) && row.rva != 0) {
                    /* Allocate and parse method body using existing function */
                    method->body = (iron_method_body_t *)iron_alloc(
                        ctx->allocator, sizeof(iron_method_body_t));
                    if (method->body) {
                        res = iron_parse_method_body(&assembly->image, row.rva,
                                                     method->body, ctx->allocator);
                        if (!IRON_RESULT_OK(res)) {
                            iron_free(ctx->allocator, method->body, sizeof(iron_method_body_t));
                            method->body = NULL;
                        }
                    }
                }
            }
        }
    }
}

/* The address below which a managed call overflows thread's native stack, computed on the first request (here is the
 * caller's stack address); 1 when the stack's bounds are unknown. */
static uintptr_t native_stack_limit(iron_thread_context_t *thread, uintptr_t here)
{
    if (thread->native_stack_limit == 0) {
        uintptr_t low;

        thread->native_stack_limit = 1;
        if (iron_thread_get_stack_low_bound(&low) && here > low) {
            uintptr_t reserve;

            /* Measured on the thread's first call, so the space left is about its whole stack. */
            reserve = (here - low) / 4;
            if (reserve > IRON_NATIVE_STACK_RESERVE) {
                reserve = IRON_NATIVE_STACK_RESERVE;
            }
            thread->native_stack_limit = low + reserve;
            thread->native_stack_span = (iron_size)(here - thread->native_stack_limit);
        }
    }
    return thread->native_stack_limit;
}

static inline uintptr_t check_native_stack(iron_thread_context_t *thread)
{
    uintptr_t here = iron_thread_stack_address();

    if (here < native_stack_limit(thread, here)) {
        iron_fail_fast("Stack overflow.");
    }
    return here;
}

uintptr_t iron_exec_check_native_stack(iron_thread_context_t *thread)
{
    return check_native_stack(thread);
}

/* Managed calls nest native calls, so deep recursion exhausts the native stack before anything else; .NET treats a
 * stack overflow as fatal, and so does this check, made on every managed call. It also measures what a call made by
 * the thread's current old-interpreter frame took, into the running average native_call_bytes (weight 1/8, so a single
 * unusually deep call, such as one through reflection or a type initializer, fades), and returns the native stack
 * address. */
static uintptr_t ensure_call_stack_space(iron_thread_context_t *thread, const iron_method_body_t *body)
{
    uintptr_t here = check_native_stack(thread);
    const iron_stack_frame_t *caller = thread->current_frame;

    /* A call from IronIR code has the activation's native frames between it and the old frame. */
    if (caller && caller != thread->ir_entry_frame && caller->native_stack > here) {
        iron_size bytes = (iron_size)(caller->native_stack - here);

        thread->native_call_bytes = thread->native_call_bytes == 0 ? bytes : thread->native_call_bytes - thread->native_call_bytes / 8u + bytes / 8u;
    }
    if (body->max_stack > thread->eval_stack.capacity - thread->eval_stack.size) {
        iron_fail_fast("Stack overflow.");
    }
    return here;
}

iron_bool iron_exec_sufficient_execution_stack(iron_thread_context_t *thread)
{
    uintptr_t here = iron_thread_stack_address();
    uintptr_t limit = native_stack_limit(thread, here);
    iron_size calls = thread->native_call_bytes * IRON_EXEC_SUFFICIENT_CALLS;
    iron_size margin = IRON_EXEC_SUFFICIENT_STACK;

    if (calls > thread->native_stack_span / 2u) {
        calls = thread->native_stack_span / 2u;
    }
    if (calls < thread->native_call_bytes * IRON_EXEC_GUARD_CALLS) {
        calls = thread->native_call_bytes * IRON_EXEC_GUARD_CALLS;
    }
    if (calls > margin) {
        margin = calls;
    }
    if (limit != 1 && (here < limit || here - limit < margin)) {
        return IRON_FALSE;
    }
    return iron_ir_stack_sufficient(thread, IRON_EXEC_SUFFICIENT_STACK);
}

/* Builds the frame of an IL method and makes it the thread's current frame; on failure nothing is left allocated. */
static iron_result_t enter_method_frame(iron_exec_context_t *ctx,
                                        iron_thread_context_t *thread,
                                        iron_runtime_method_t *method,
                                        iron_stack_value_t *args,
                                        iron_u32 arg_count,
                                        iron_stack_frame_t *frame)
{
    iron_u32 i;

    /* Set up stack frame */
    memset(frame, 0, sizeof(*frame));
    frame->method = method;
    frame->code = method->body->code;
    frame->code_size = method->body->code_size;
    frame->ip = 0;
    frame->stack_base = thread->eval_stack.size;
    frame->prev = thread->current_frame;
    frame->arena_mark = iron_arena_save(&thread->frame_arena);
    
    /* Load and allocate strongly typed local slots. */
    {
        iron_assembly_t *assembly;
        iron_result_t local_result;

        assembly = method->declaring_type && method->declaring_type->module ? method->declaring_type->module->assembly : NULL;
        if (method->body->local_var_sig_token != 0 && !method->locals) {
            local_result = iron_method_load_locals(assembly, method);
            if (!IRON_RESULT_OK(local_result)) {
                return local_result;
            }
        }

        if (method->local_count != 0) {
            frame->locals = (iron_stack_value_t *)iron_alloc(iron_arena_allocator(&thread->frame_arena), (iron_size)method->local_count * sizeof(iron_stack_value_t));
            if (!frame->locals) {
                return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate method local values");
            }
            memset(frame->locals, 0, (iron_size)method->local_count * sizeof(iron_stack_value_t));
            frame->local_count = method->local_count;
        }
    }
    
    /* Copy arguments */
    if (arg_count > 0 && args) {
        frame->args = (iron_stack_value_t *)iron_alloc(iron_arena_allocator(&thread->frame_arena), arg_count * sizeof(iron_stack_value_t));
        if (!frame->args) {
            iron_arena_restore(&thread->frame_arena, frame->arena_mark);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate method argument values");
        }
        for (i = 0; i < arg_count; i++) {
            frame->args[i] = args[i];
        }
        frame->arg_count = arg_count;
    }
    
    /* Push frame */
    thread->current_frame = frame;

    for (i = 0; i < frame->local_count; i++) {
        if (!method->locals || !method->locals[i] || !iron_stack_value_init_default(ctx, &frame->locals[i], method->locals[i])) {
            iron_string_builder_t local_name;
            char local_name_buffer[IRON_TYPE_NAME_BUFFER_SIZE];

            iron_sb_init_buffer(&local_name, ctx->allocator, local_name_buffer, sizeof(local_name_buffer));
            if (method->locals && method->locals[i]) {
                iron_type_append_name(&local_name, method->locals[i], IRON_TYPE_NAME_TO_STRING);
            }
            IRON_ERROR_EXEC("Failed to initialize local %u (%s) in method %s", i, local_name.data ? local_name.data : "<unknown>",
                            method->name ? method->name : "<unknown>");
            iron_sb_destroy(&local_name);
            thread->current_frame = frame->prev;
            iron_arena_restore(&thread->frame_arena, frame->arena_mark);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to initialize method local values");
        }
    }
    return IRON_SUCCESS;
}

iron_result_t iron_exec_method(iron_exec_context_t *ctx,
                               iron_runtime_method_t *method,
                               iron_stack_value_t *args,
                               iron_u32 arg_count,
                               iron_stack_value_t *result)
{
    iron_internal_call_fn icall;
    iron_bool prologue_acquired;
    iron_thread_context_t *thread;
    
    if (!ctx || !method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid context or method");
    }
    
    if (result) {
        memset(result, 0, sizeof(*result));
        result->type = IRON_VAL_VOID;
    }
    
    /* Check if this is an internal call */
    if (method->is_internal_call) {
        icall = iron_lookup_internal_call(ctx, method);
        if (icall) {
            return icall(ctx, args, arg_count, result);
        }
        /* Try to find by name pattern */
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "Internal call not registered");
    }

    /* Methods the runtime implements without IL: a delegate type's constructor and Invoke (II.14.6), reached here from
     * reflection invoke and native callers; call instructions dispatch them in call_method. */
    if ((method->impl_attrs & IRON_IMPL_CODE_TYPE_MASK) == IRON_IMPL_RUNTIME) {
        return iron_exec_invoke_runtime_method(ctx, method, args, arg_count, result);
    }
    
    /* The prologue allocates (locals, possibly a collection) and publishes the frame, so it runs under the execution
     * lock; the instruction loop below takes the lock per instruction. */
    thread = iron_exec_get_current_thread(ctx);
    prologue_acquired = iron_exec_enter_execution_as(thread);
    load_method_body_lazily(ctx, method);
    if (!method->body || !method->body->code) {
        iron_exec_leave_execution_as(thread, prologue_acquired);
        return IRON_ERROR(IRON_ERR_NOT_IMPLEMENTED, "Method has no IL body");
    }

    /* IronIR runs the method when it is selected and its translator supports the method (docs/design/ironir.md,
     * section 14); the activation keeps the execution lock and hands it over at its polls. */
    if (thread && ctx->engine == IRON_EXEC_ENGINE_IR) {
        struct iron_ir_method *ir = iron_ir_prepare(thread, method);

        if (ir && iron_ir_arguments_supported(ir, args, arg_count)) {
            iron_result_t ir_result;

            (void)ensure_call_stack_space(thread, method->body);
            ir_result = iron_ir_execute(thread, ir, args, arg_count, result);
            iron_exec_leave_execution_as(thread, prologue_acquired);
            return ir_result;
        }
    }
    
    /* Execute IL code using interpreter */
    {
        iron_stack_frame_t frame;
        iron_interp_result_t interp_result;
        iron_u32 instruction_ip;
        iron_u32 stack_base; /* Save stack size before method execution */
        iron_bool cleanup_execution_acquired;
        iron_bool execution_acquired;
        iron_result_t frame_result;
        uintptr_t native_stack;
        
        if (!thread) {
            iron_exec_leave_execution_as(thread, prologue_acquired);
            return IRON_ERROR(IRON_ERR_INVALID_STATE, "No thread context");
        }
        
        /* Save current stack size - this is the "base" for this method call */
        stack_base = thread->eval_stack.size;
        
        native_stack = ensure_call_stack_space(thread, method->body);
        frame_result = enter_method_frame(ctx, thread, method, args, arg_count, &frame);
        frame.native_stack = native_stack;
        iron_exec_leave_execution_as(thread, prologue_acquired);
        if (!IRON_RESULT_OK(frame_result)) {
            return frame_result;
        }

        /* Execute instructions until return or an exception that has no handler
         * in this frame. Each iteration retains the throwing instruction offset,
         * because call instructions save their continuation before invoking the
         * target and the continuation may be outside the protected region. */
        execution_acquired = IRON_FALSE;
        for (;;) {
            /* The frame that took the lock releases it on its exception and return paths below; blocking calls suspend
             * it. After each run of up to IRON_EXECUTION_QUANTUM instructions, in any frame, it is handed to a waiting
             * thread. */
            if (!thread->owns_execution_lock) {
                execution_acquired = iron_exec_enter_execution_as(thread) || execution_acquired;
            }
            interp_result = iron_exec_instructions(thread, IRON_EXECUTION_QUANTUM);
            if (interp_result == IRON_INTERP_OK) {
                iron_exec_yield_execution(thread);
                continue;
            }
            instruction_ip = frame.instruction_ip;

            /* An instruction that failed because an allocation ran out of memory raises OutOfMemoryException. Any other
             * instruction that cannot execute (malformed IL, an operation the interpreter rejects) is reported as .NET
             * reports invalid IL, so managed code can catch it; only failing to create that exception stays an error. */
            if (interp_result == IRON_INTERP_ERROR && ctx->gc.allocation_failed) {
                interp_result = iron_throw_out_of_memory(thread);
            } else if (interp_result == IRON_INTERP_ERROR &&
                       iron_throw_new(thread, "System.InvalidProgramException", "Common Language Runtime detected an invalid program.")) {
                interp_result = IRON_INTERP_EXCEPTION;
            }

            if (interp_result == IRON_INTERP_EXCEPTION && thread->exception_state.current_exception) {
                iron_stack_frame_t *handler_frame;
                iron_u32 handler_index;
                iron_u32 continuation_ip;
                iron_u32 search_offset;

                if ((frame.flags & IRON_FRAME_FILTER) != 0 && frame.filter_exception) {
                    thread->exception_state.current_exception = frame.filter_exception;
                    frame.filter_exception = NULL;
                    frame.flags &= ~IRON_FRAME_FILTER;
                    frame.flags |= IRON_FRAME_FILTER_REJECTED;
                    thread->eval_stack.size = stack_base;
                }

                continuation_ip = frame.ip;
                search_offset = (frame.flags & IRON_FRAME_FILTER_REJECTED) != 0 ? frame.exception_search_offset : instruction_ip;
                frame.ip = search_offset;
                handler_frame = NULL;
                handler_index = 0;
                if (iron_find_exception_handler(thread, thread->exception_state.current_exception, &handler_frame, &handler_index) && handler_frame == &frame) {
                    iron_exception_clause_t *clause;
                    iron_u32 clause_kind;
                    iron_stack_value_t exception_value;

                    clause = &method->body->exceptions[handler_index];
                    clause_kind = clause->flags & (IRON_EX_CLAUSE_FILTER | IRON_EX_CLAUSE_FINALLY | IRON_EX_CLAUSE_FAULT);
                    thread->eval_stack.size = stack_base;
                    /* An exception leaving a catch handler ends that catch, unless the new handler lies inside it. */
                    iron_exec_end_catches(thread, clause_kind == IRON_EX_CLAUSE_FILTER ? clause->u.filter_offset : clause->handler_offset);
                    iron_exec_discard_finally(thread, clause_kind == IRON_EX_CLAUSE_FILTER ? clause->u.filter_offset : clause->handler_offset);
                    frame.exception_handler_index = handler_index;
                    if (clause_kind == IRON_EX_CLAUSE_FILTER) {
                        memset(&exception_value, 0, sizeof(exception_value));
                        exception_value.type = IRON_VAL_OBJ;
                        exception_value.value.obj = thread->exception_state.current_exception;
                        iron_stack_push(&thread->eval_stack, exception_value);
                        frame.exception_search_offset = search_offset;
                        frame.exception_filter_try_length = clause->try_length;
                        frame.filter_exception = thread->exception_state.current_exception;
                        frame.flags &= ~IRON_FRAME_FILTER_REJECTED;
                        frame.flags |= IRON_FRAME_FILTER;
                        frame.ip = clause->u.filter_offset;
                    } else if (clause_kind == IRON_EX_CLAUSE_FINALLY || clause_kind == IRON_EX_CLAUSE_FAULT) {
                        frame.filter_exception = NULL;
                        frame.flags &= ~IRON_FRAME_FILTER_REJECTED;
                        if (!iron_exec_enter_finally(thread, handler_index, 0, 0, thread->exception_state.current_exception)) {
                            interp_result = IRON_INTERP_ERROR;
                            iron_exec_leave_execution_as(thread, execution_acquired);
                            break;
                        }
                    } else {
                        if (!iron_exec_enter_catch(thread, clause, thread->exception_state.current_exception)) {
                            interp_result = IRON_INTERP_ERROR;
                            iron_exec_leave_execution_as(thread, execution_acquired);
                            break;
                        }
                        memset(&exception_value, 0, sizeof(exception_value));
                        exception_value.type = IRON_VAL_OBJ;
                        exception_value.value.obj = thread->exception_state.current_exception;
                        iron_stack_push(&thread->eval_stack, exception_value);
                        frame.filter_exception = NULL;
                        frame.flags &= ~IRON_FRAME_FILTER_REJECTED;
                        frame.flags |= IRON_FRAME_EXCEPTION;
                        frame.ip = clause->handler_offset;
                    }
                    interp_result = IRON_INTERP_OK;
                    iron_exec_leave_execution_as(thread, execution_acquired);
                    continue;
                }
                frame.ip = continuation_ip;
            }

            iron_exec_leave_execution_as(thread, execution_acquired);
            break;
        }
        
        /* Keep continuation removal and frame-root cleanup atomic with respect to GC. */
        cleanup_execution_acquired = iron_exec_enter_execution_as(thread);
        iron_exec_discard_finally(thread, UINT32_MAX);
        iron_exec_end_catches(thread, UINT32_MAX);
        thread->current_frame = frame.prev;
        
        /* Get return value from stack if any (only values pushed by this method) */
        if (result && thread->eval_stack.size > stack_base) {
            *result = iron_stack_pop(&thread->eval_stack);
            /* result->type is already set by the pop operation */
        }
        /* If no value was returned, result->type remains 0xFF (void) */
        
        /* Restore stack to base - remove any leftover values from this method */
        thread->eval_stack.size = stack_base;
        
        /* The frame's locals, arguments and localloc memory live in the thread's frame arena. */
        iron_arena_restore(&thread->frame_arena, frame.arena_mark);

        iron_exec_leave_execution_as(thread, cleanup_execution_acquired);
        
        if (interp_result == IRON_INTERP_RETURN) {
            return IRON_SUCCESS;
        } else if (interp_result == IRON_INTERP_EXCEPTION) {
            return IRON_ERROR(IRON_ERR_EXCEPTION, "Unhandled exception");
        } else {
            return IRON_ERROR(IRON_ERR_EXECUTION, "Execution error");
        }
    }
}
