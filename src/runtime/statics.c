/*
 * IronNet CLR Interpreter
 * statics.c - Static field storage and type initializers
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

/* Lays out and allocates the static fields of type on its first static access (iron_field_get_address). */
static iron_result_t compute_static_field_layout(iron_runtime_type_t *type)
{
    iron_u32 static_offset;
    iron_u32 static_max_align;
    iron_u32 effective_packing;
    iron_u32 i;
    iron_allocator_t *allocator;

    /* A static field of a value type that cannot be laid out yet (it is loading further up the call stack, or failed)
     * leaves the layout pending; the next static access tries again. */
    for (i = 0; i < type->field_count; i++) {
        iron_runtime_field_t *field = type->fields[i];

        if (field && (field->attrs & IRON_FIELD_STATIC) != 0 && (field->attrs & IRON_FIELD_LITERAL) == 0 &&
            field->field_type && field->field_type != type &&
            (field->field_type->kind == IRON_KIND_VALUETYPE || field->field_type->kind == IRON_KIND_ENUM) &&
            (field->field_type->layout_in_progress || !IRON_RESULT_OK(iron_type_compute_layout(field->field_type)))) {
            type->static_layout_pending = IRON_TRUE;
            return IRON_SUCCESS;
        }
    }
    type->static_layout_pending = IRON_FALSE;

    allocator = type->module && type->module->assembly ? type->module->assembly->allocator : NULL;
    static_offset = 0;
    static_max_align = 1;
    effective_packing = type->packing_size != 0 ? type->packing_size : 8;

    for (i = 0; i < type->field_count; i++) {
        iron_runtime_field_t *field;
        iron_u32 field_size;
        iron_u32 field_align;

        field = type->fields[i];
        if (!field || (field->attrs & IRON_FIELD_STATIC) == 0 || (field->attrs & IRON_FIELD_LITERAL) != 0) {
            continue;
        }

        field_size = field->field_type ? (iron_u32)iron_type_storage_size(field->field_type) : field->size;
        if (field_size == 0) {
            field_size = (iron_u32)sizeof(void *);
        }
        if (field->field_type && (field->field_type->kind == IRON_KIND_VALUETYPE || field->field_type->kind == IRON_KIND_ENUM)) {
            field_align = field->field_type->alignment;
        } else {
            field_align = field_size;
        }
        if (field_align == 0) {
            field_align = (iron_u32)sizeof(void *);
        }
        if (field_align > effective_packing) {
            field_align = effective_packing;
        }
        if (static_offset > UINT32_MAX - (field_align - 1)) {
            return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static field alignment exceeds the supported storage size");
        }

        static_offset = (static_offset + field_align - 1) & ~(field_align - 1);
        if (static_offset > UINT32_MAX - field_size) {
            return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static fields exceed the supported storage size");
        }

        field->offset = static_offset;
        field->size = field_size;
        static_offset += field_size;
        if (field_align > static_max_align) {
            static_max_align = field_align;
        }
    }

    if (static_offset == 0) {
        return IRON_SUCCESS;
    }
    if (static_offset > UINT32_MAX - (static_max_align - 1)) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static field storage alignment exceeds the supported size");
    }
    static_offset = (static_offset + static_max_align - 1) & ~(static_max_align - 1);
    if (!allocator) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Type with static fields has no allocator");
    }

    type->static_data = iron_alloc(allocator, static_offset);
    if (!type->static_data) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate static field storage");
    }
    memset(type->static_data, 0, static_offset);
    type->static_data_size = static_offset;
    return IRON_SUCCESS;
}

/* Whether thread waiting for type would close a cycle of threads that each wait for a type initializer another one of
 * them runs (II.10.5.3.3: such a thread proceeds instead of deadlocking). Read under the execution lock. */
static iron_bool type_init_wait_would_deadlock(iron_exec_context_t *ctx, const iron_runtime_type_t *type, const iron_thread_context_t *thread)
{
    const iron_thread_context_t *owner = type->static_init_thread;
    iron_u32 thread_count;
    iron_u32 steps;

    /* A chain of waits visits each thread at most once unless it loops. thread_count is guarded by thread_lock. */
    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    thread_count = ctx->thread_count;
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
    for (steps = 0; owner && steps <= thread_count; steps++) {
        const iron_runtime_type_t *awaited;

        if (owner == thread) {
            return IRON_TRUE;
        }
        awaited = owner->waiting_for_type_init;
        if (!awaited || !awaited->static_initializing) {
            return IRON_FALSE;
        }
        owner = awaited->static_init_thread;
    }
    return IRON_FALSE;
}

static iron_result_t rethrow_type_initializer_failure(iron_thread_context_t *thread, iron_runtime_type_t *type)
{
    if (thread) {
        iron_throw(thread, (iron_exception_t *)type->static_init_exception->target);
    }
    return IRON_ERROR(IRON_ERR_EXCEPTION, "The type initializer threw an exception");
}

iron_result_t iron_type_init_static(iron_runtime_type_t *type, iron_exec_context_t *ctx)
{
    iron_stack_value_t result;
    iron_result_t execution_result;
    iron_thread_context_t *thread;

    if (!type || !ctx) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid type initialization parameters");
    }
    if (type->static_initialized) {
        return IRON_SUCCESS;
    }

    thread = iron_exec_get_current_thread(ctx);
    if (type->static_init_exception) {
        return rethrow_type_initializer_failure(thread, type);
    }
    /* II.10.5.3.3: the thread running the initializer sees the statics as they are; any other thread waits until the
     * initializer has finished, unless waiting would deadlock. The initializer's thread hands the execution lock over
     * between instructions, so waiting gives up the lock until the type is initialized. */
    while (type->static_initializing && !type->static_initialized) {
        iron_bool suspended;

        if (!thread || type->static_init_thread == thread || type_init_wait_would_deadlock(ctx, type, thread)) {
            return IRON_SUCCESS;
        }
        thread->waiting_for_type_init = type;
        suspended = iron_exec_suspend_execution(ctx);
        iron_thread_yield();
        iron_exec_resume_execution(ctx, suspended);
        thread->waiting_for_type_init = NULL;
    }
    if (type->static_initialized) {
        return IRON_SUCCESS;
    }
    if (type->static_init_exception) {
        return rethrow_type_initializer_failure(thread, type);
    }

    type->static_initializing = IRON_TRUE;
    type->static_init_thread = thread;
    if (type->type_initializer) {
        memset(&result, 0, sizeof(result));
        result.type = IRON_VAL_VOID;
        execution_result = iron_exec_method(ctx, type->type_initializer, NULL, 0, &result);
        if (!IRON_RESULT_OK(execution_result)) {
            iron_exception_t *wrapper;

            /* II.10.5.3.3: a failed initializer is not run again; every later access raises the same exception. */
            wrapper = execution_result.error == IRON_ERR_EXCEPTION ? iron_exec_wrap_type_initializer_failure(thread, type) : NULL;
            if (wrapper) {
                type->static_init_exception = iron_gc_handle_alloc(&ctx->gc, wrapper, IRON_GC_HANDLE_NORMAL);
            }
            type->static_initializing = IRON_FALSE;
            type->static_init_thread = NULL;
            if (type->static_init_exception) {
                return rethrow_type_initializer_failure(thread, type);
            }
            return execution_result;
        }
    }

    type->static_initialized = IRON_TRUE;
    type->static_initializing = IRON_FALSE;
    type->static_init_thread = NULL;
    return IRON_SUCCESS;
}

static iron_bool static_field_fits(const iron_runtime_field_t *field)
{
    const iron_runtime_type_t *owner = field->declaring_type;
    iron_size size = field->field_type ? iron_type_storage_size(field->field_type) : field->size;

    return owner->static_data && !owner->static_layout_pending && iron_range_fits(owner->static_data_size, field->offset, size);
}

void *iron_field_get_address(iron_runtime_field_t *field, void *instance)
{
    if (!field) return NULL;
    
    if (field->attrs & IRON_FIELD_STATIC) {
        iron_runtime_type_t *owner = field->declaring_type;

        if (!owner) {
            return NULL;
        }
        if (!owner->static_data || owner->static_layout_pending) {
            (void)compute_static_field_layout(owner);
        }
        return static_field_fits(field) ? (char *)owner->static_data + field->offset : NULL;
    }
    
    if (!instance) return NULL;
    return (char *)instance + field->offset;
}
