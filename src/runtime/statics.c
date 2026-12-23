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

/* Where the fields of one static storage block go: the type's static data, or each thread's block of thread statics. */
typedef struct static_block_layout {
    iron_u32 size;
    iron_u32 max_align;
} static_block_layout_t;

/* Places field in block at the next offset its alignment allows (capped by the type's packing). */
static iron_result_t place_static_field(static_block_layout_t *block, iron_runtime_field_t *field, iron_u32 packing)
{
    iron_u32 field_size;
    iron_u32 field_align;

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
    if (field_align > packing) {
        field_align = packing;
    }
    if (block->size > UINT32_MAX - (field_align - 1)) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static field alignment exceeds the supported storage size");
    }

    block->size = (block->size + field_align - 1) & ~(field_align - 1);
    if (block->size > UINT32_MAX - field_size) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static fields exceed the supported storage size");
    }

    field->offset = block->size;
    field->size = field_size;
    block->size += field_size;
    if (field_align > block->max_align) {
        block->max_align = field_align;
    }
    return IRON_SUCCESS;
}

/* Rounds the size of block up to its alignment. */
static iron_result_t finish_static_block(static_block_layout_t *block)
{
    if (block->size > UINT32_MAX - (block->max_align - 1)) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Static field storage alignment exceeds the supported size");
    }
    block->size = (block->size + block->max_align - 1) & ~(block->max_align - 1);
    return IRON_SUCCESS;
}

/* The first size of the domain's lists of types (thread_static_types, static_root_types); they double when full. */
#define DOMAIN_TYPE_LIST_FIRST_CAPACITY 16u

/* Makes room for one more type in the domain list *types of *capacity entries, count of them used. */
static iron_result_t reserve_domain_type_list(iron_domain_t *domain, iron_runtime_type_t ***types, iron_u32 count, iron_u32 *capacity)
{
    iron_u32 grown;
    iron_runtime_type_t **list;
    iron_size bytes;

    if (count < *capacity) {
        return IRON_SUCCESS;
    }
    grown = *capacity != 0 ? *capacity * 2 : DOMAIN_TYPE_LIST_FIRST_CAPACITY;
    if (grown <= *capacity || !iron_size_mul_add(grown, sizeof(*list), 0, &bytes)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Too many types with static fields");
    }
    list = (iron_runtime_type_t **)iron_realloc(domain->allocator, *types, *capacity * sizeof(*list), bytes);
    if (!list) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to grow a list of types with static fields");
    }
    *types = list;
    *capacity = grown;
    return IRON_SUCCESS;
}

/* Gives type the next slot of the domain's thread static blocks. */
static iron_result_t register_thread_static_type(iron_domain_t *domain, iron_runtime_type_t *type)
{
    iron_result_t result = reserve_domain_type_list(domain, &domain->thread_static_types, domain->thread_static_type_count,
                                                    &domain->thread_static_type_capacity);

    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    type->thread_static_slot = domain->thread_static_type_count;
    domain->thread_static_types[domain->thread_static_type_count++] = type;
    return IRON_SUCCESS;
}

/* Lays out the static fields of type on its first static access: the fields shared by every thread in static_data,
 * allocated here, and the [ThreadStatic] fields in a block of thread_static_size bytes each thread allocates on its
 * first access (iron_field_get_thread_static_address). Literal and RVA fields get no storage. */
static iron_result_t compute_static_field_layout(iron_runtime_type_t *type)
{
    static_block_layout_t shared = { 0, 1 };
    static_block_layout_t per_thread = { 0, 1 };
    iron_u32 packing;
    iron_u32 i;
    iron_allocator_t *allocator;
    iron_domain_t *domain;
    iron_result_t result;

    /* A static field of a value type that cannot be laid out yet (it is loading further up the call stack, or failed)
     * leaves static_layout_computed unset; the next static access tries again. */
    for (i = 0; i < type->field_count; i++) {
        iron_runtime_field_t *field = type->fields[i];

        if (field && iron_field_has_static_storage(field) && field->field_type && field->field_type != type &&
            (field->field_type->kind == IRON_KIND_VALUETYPE || field->field_type->kind == IRON_KIND_ENUM) &&
            (field->field_type->layout_in_progress || !IRON_RESULT_OK(iron_type_compute_layout(field->field_type)))) {
            return IRON_SUCCESS;
        }
    }

    allocator = type->module && type->module->assembly ? type->module->assembly->allocator : NULL;
    domain = type->module && type->module->assembly ? type->module->assembly->domain : NULL;
    packing = type->packing_size != 0 ? type->packing_size : 8;

    for (i = 0; i < type->field_count; i++) {
        iron_runtime_field_t *field = type->fields[i];

        if (!field || !iron_field_has_static_storage(field)) {
            continue;
        }
        result = place_static_field(iron_field_is_thread_static(field) ? &per_thread : &shared, field, packing);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }
    result = finish_static_block(&shared);
    if (IRON_RESULT_OK(result)) {
        result = finish_static_block(&per_thread);
    }
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    if ((shared.size != 0 || per_thread.size != 0) && (!allocator || !domain)) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Type with static fields has no allocator");
    }
    /* The collector scans statics through a descriptor it cannot build during a collection, and only the static data
     * of the types listed in static_root_types. */
    if (shared.size != 0 || per_thread.size != 0) {
        result = iron_gc_type_prepare_statics(domain->allocator, type);
        if (IRON_RESULT_OK(result) && shared.size != 0 && iron_gc_statics_have_references(type)) {
            result = reserve_domain_type_list(domain, &domain->static_root_types, domain->static_root_type_count, &domain->static_root_type_capacity);
        }
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }

    /* A layout retried after a failed allocation keeps the slot it registered. */
    if (per_thread.size != 0 && type->thread_static_size == 0) {
        result = register_thread_static_type(domain, type);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
        type->thread_static_size = per_thread.size;
    }
    if (shared.size != 0) {
        type->static_data = iron_alloc(allocator, shared.size);
        if (!type->static_data) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate static field storage");
        }
        memset(type->static_data, 0, shared.size);
        type->static_data_size = shared.size;
        if (iron_gc_statics_have_references(type)) {
            domain->static_root_types[domain->static_root_type_count++] = type;
        }
    }
    type->static_layout_computed = IRON_TRUE;
    return IRON_SUCCESS;
}

/* Lays out the statics of owner unless done; IRON_FALSE while the layout is pending or failed. */
static iron_bool ensure_static_layout(iron_runtime_type_t *owner)
{
    if (!owner->static_layout_computed) {
        (void)compute_static_field_layout(owner);
    }
    return owner->static_layout_computed;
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
        iron_throw(thread, (iron_exception_t *)iron_gc_handle_get_target(type->static_init_exception));
    }
    return IRON_ERROR(IRON_ERR_EXCEPTION, "The type initializer threw an exception");
}

/* Ends the initializer run of type, successful or not, and wakes the threads waiting for it. */
static void finish_type_initializer(iron_domain_t *domain, iron_runtime_type_t *type, iron_bool initialized)
{
    iron_mutex_lock(&domain->type_init_lock);
    type->static_initialized = initialized;
    type->static_initializing = IRON_FALSE;
    type->static_init_thread = NULL;
    iron_cond_broadcast(&domain->type_init_done);
    iron_mutex_unlock(&domain->type_init_lock);
}

iron_result_t iron_type_init_static(iron_runtime_type_t *type, iron_exec_context_t *ctx)
{
    iron_stack_value_t result;
    iron_result_t execution_result;
    iron_thread_context_t *thread;
    iron_domain_t *domain;

    if (!type || !ctx || !ctx->domain) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid type initialization parameters");
    }
    if (type->static_initialized) {
        return IRON_SUCCESS;
    }

    domain = ctx->domain;
    thread = iron_exec_get_current_thread(ctx);
    if (type->static_init_exception) {
        return rethrow_type_initializer_failure(thread, type);
    }
    /* II.10.5.3.3: the thread running the initializer sees the statics as they are; any other thread waits until the
     * initializer has finished, unless waiting would deadlock. The waiting thread gives up the execution lock and sleeps
     * on type_init_done, which the initializer's thread broadcasts when it ends. A wait that would close a cycle of
     * waiting threads is not started; one that a cycle closes later is broken by the thread that would close it. */
    while (type->static_initializing && !type->static_initialized) {
        iron_bool suspended;

        if (!thread || type->static_init_thread == thread || type_init_wait_would_deadlock(ctx, type, thread)) {
            return IRON_SUCCESS;
        }
        thread->waiting_for_type_init = type;
        suspended = iron_exec_suspend_execution(ctx);
        iron_mutex_lock(&domain->type_init_lock);
        while (type->static_initializing && !type->static_initialized) {
            iron_cond_wait(&domain->type_init_done, &domain->type_init_lock);
        }
        iron_mutex_unlock(&domain->type_init_lock);
        iron_exec_resume_execution(ctx, suspended);
        thread->waiting_for_type_init = NULL;
    }
    if (type->static_initialized) {
        return IRON_SUCCESS;
    }
    if (type->static_init_exception) {
        return rethrow_type_initializer_failure(thread, type);
    }

    iron_mutex_lock(&domain->type_init_lock);
    type->static_initializing = IRON_TRUE;
    type->static_init_thread = thread;
    iron_mutex_unlock(&domain->type_init_lock);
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
            finish_type_initializer(domain, type, IRON_FALSE);
            if (type->static_init_exception) {
                return rethrow_type_initializer_failure(thread, type);
            }
            return execution_result;
        }
    }

    finish_type_initializer(domain, type, IRON_TRUE);
    return IRON_SUCCESS;
}

static iron_size static_field_size(const iron_runtime_field_t *field)
{
    return field->field_type ? iron_type_storage_size(field->field_type) : field->size;
}

void *iron_field_get_address(iron_runtime_field_t *field, void *instance)
{
    iron_runtime_type_t *owner;

    if (!field) {
        return NULL;
    }
    if ((field->attrs & IRON_FIELD_STATIC) == 0) {
        return instance ? (char *)instance + field->offset : NULL;
    }

    owner = field->declaring_type;
    if (!owner || iron_field_is_thread_static(field)) {
        return NULL;
    }
    /* II.16.3.2: a field with an RVA lives in the image at that address. The image is the loader's own writable copy of
     * the file (iron_pe_load_file, iron_assembly_load_memory), so writes through the address are allowed, as .NET maps
     * the section copy-on-write. The bytes stay in the file's (little-endian) order. */
    if ((field->attrs & IRON_FIELD_HAS_FIELD_RVA) != 0) {
        return field->rva_data && static_field_size(field) <= field->rva_size ? (void *)(uintptr_t)field->rva_data : NULL;
    }
    if (!ensure_static_layout(owner) || !owner->static_data || !iron_range_fits(owner->static_data_size, field->offset, static_field_size(field))) {
        return NULL;
    }
    return (char *)owner->static_data + field->offset;
}

/* Makes thread's table of blocks cover every slot the domain has given out so far. */
static iron_thread_statics_t *thread_statics_reserve(iron_domain_t *domain, iron_thread_context_t *thread)
{
    iron_thread_statics_t *statics = thread->thread_statics;
    void **blocks;
    iron_u32 count = domain->thread_static_type_count;

    if (!statics) {
        statics = (iron_thread_statics_t *)iron_alloc(domain->allocator, sizeof(*statics));
        if (!statics) {
            return NULL;
        }
        statics->blocks = NULL;
        statics->count = 0;
        thread->thread_statics = statics;
    }
    if (statics->count >= count) {
        return statics;
    }
    blocks = (void **)iron_realloc(domain->allocator, statics->blocks, statics->count * sizeof(*blocks), count * sizeof(*blocks));
    if (!blocks) {
        return NULL;
    }
    memset(blocks + statics->count, 0, (count - statics->count) * sizeof(*blocks));
    statics->blocks = blocks;
    statics->count = count;
    return statics;
}

void *iron_field_get_thread_static_address(iron_runtime_field_t *field, iron_thread_context_t *thread)
{
    iron_runtime_type_t *owner;
    iron_domain_t *domain;
    iron_thread_statics_t *statics;
    iron_u32 slot;

    if (!field || !thread || !iron_field_is_thread_static(field) || !(owner = field->declaring_type) || !ensure_static_layout(owner) ||
        !iron_range_fits(owner->thread_static_size, field->offset, static_field_size(field))) {
        return NULL;
    }
    slot = owner->thread_static_slot;
    statics = thread->thread_statics;
    if (!statics || slot >= statics->count || !statics->blocks[slot]) {
        void *block;

        domain = owner->module->assembly->domain;
        statics = thread_statics_reserve(domain, thread);
        if (!statics || slot >= statics->count) {
            return NULL;
        }
        block = iron_alloc(domain->allocator, owner->thread_static_size);
        if (!block) {
            return NULL;
        }
        memset(block, 0, owner->thread_static_size);
        statics->blocks[slot] = block;
    }
    return (char *)statics->blocks[slot] + field->offset;
}

void iron_thread_statics_release(iron_domain_t *domain, iron_thread_context_t *thread)
{
    iron_thread_statics_t *statics;
    iron_u32 slot;

    if (!domain || !thread || !thread->thread_statics) {
        return;
    }
    statics = thread->thread_statics;
    for (slot = 0; slot < statics->count; slot++) {
        if (statics->blocks[slot]) {
            iron_free(domain->allocator, statics->blocks[slot], domain->thread_static_types[slot]->thread_static_size);
        }
    }
    if (statics->blocks) {
        iron_free(domain->allocator, statics->blocks, statics->count * sizeof(*statics->blocks));
    }
    iron_free(domain->allocator, statics, sizeof(*statics));
    thread->thread_statics = NULL;
}
