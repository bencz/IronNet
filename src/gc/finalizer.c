/*
 * IronNet CLR Interpreter
 * finalizer.c - Finalization: the finalizable list, the ready queue and the finalizer thread (docs/design/gc.md,
 * section 8)
 */

#include "gc_internal.h"
#include "iron/exec.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>

/* The first capacity of the finalizable list and of the ready queue; they double when full. */
#define GC_FINALIZATION_FIRST_CAPACITY 64u

/* The collector's finalization state. The lists and running are read and written under the execution lock (the
 * collector, allocation, the finalizer thread); mutex guards signaled, stop and idle_generation, which threads read
 * after giving up the execution lock. Lock order: the execution lock, then mutex. */
struct iron_gc_finalization {
    /* Objects registered for finalization and not queued yet: one entry per registration (allocation of an instance of
     * a type with a finalizer, GC.ReRegisterForFinalize), so an object registered twice is finalized twice, as on .NET. */
    void **finalizable;
    iron_size finalizable_count;
    iron_size finalizable_capacity;

    /* Objects found dead whose finalizers have yet to run, in order (a ring of ready_capacity entries from ready_head):
     * a root, as is running, the object whose finalizer runs now. */
    void **ready;
    iron_size ready_head;
    iron_size ready_count;
    iron_size ready_capacity;
    void *running;

    /* The ready queue could not be reserved before this collection: every registered object is kept (marked). */
    iron_bool keep_all;

    /* The finalizer thread, started at the end of the first collection that queues an object; NULL before. */
    iron_thread_context_t *thread;

    iron_mutex_t mutex;
    iron_cond_t work;               /* signaled when objects are queued or stop is set */
    iron_cond_t idle;               /* broadcast when idle_generation changes */
    iron_bool signaled;
    iron_bool stop;
    iron_u64 idle_generation;       /* incremented each time the finalizer thread finds the queue empty, and at stop */
};

iron_result_t iron_gc_finalization_init(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization;
    iron_result_t result;

    finalization = (struct iron_gc_finalization *)iron_alloc(gc->allocator, sizeof(*finalization));
    if (!finalization) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the finalization state");
    }
    memset(finalization, 0, sizeof(*finalization));
    result = iron_mutex_init(&finalization->mutex);
    if (IRON_RESULT_OK(result)) {
        result = iron_cond_init(&finalization->work);
        if (IRON_RESULT_OK(result)) {
            result = iron_cond_init(&finalization->idle);
            if (!IRON_RESULT_OK(result)) {
                iron_cond_destroy(&finalization->work);
            }
        }
        if (!IRON_RESULT_OK(result)) {
            iron_mutex_destroy(&finalization->mutex);
        }
    }
    if (!IRON_RESULT_OK(result)) {
        iron_free(gc->allocator, finalization, sizeof(*finalization));
        return result;
    }
    gc->finalization = finalization;
    return IRON_SUCCESS;
}

void iron_gc_finalization_destroy(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;

    if (!finalization) {
        return;
    }
    if (finalization->finalizable) {
        iron_free(gc->allocator, finalization->finalizable, finalization->finalizable_capacity * sizeof(void *));
    }
    if (finalization->ready) {
        iron_free(gc->allocator, finalization->ready, finalization->ready_capacity * sizeof(void *));
    }
    iron_cond_destroy(&finalization->idle);
    iron_cond_destroy(&finalization->work);
    iron_mutex_destroy(&finalization->mutex);
    iron_free(gc->allocator, finalization, sizeof(*finalization));
    gc->finalization = NULL;
}

/* A capacity of at least needed entries, doubling from current; 0 when it cannot be represented. */
static iron_size gc_finalization_grown_capacity(iron_size current, iron_size needed)
{
    iron_size capacity = current != 0 ? current : GC_FINALIZATION_FIRST_CAPACITY;
    iron_size bytes;

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) {
            return 0;
        }
        capacity *= 2;
    }
    return iron_size_mul_add(capacity, sizeof(void *), 0, &bytes) ? capacity : 0;
}

iron_bool iron_gc_finalization_reserve(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_size capacity;
    void **grown;

    if (finalization->finalizable_count < finalization->finalizable_capacity) {
        return IRON_TRUE;
    }
    capacity = gc_finalization_grown_capacity(finalization->finalizable_capacity, finalization->finalizable_count + 1);
    grown = capacity != 0 ? (void **)iron_realloc(gc->allocator, finalization->finalizable, finalization->finalizable_capacity * sizeof(void *),
                                                  capacity * sizeof(void *))
                          : NULL;
    if (!grown) {
        return IRON_FALSE;
    }
    finalization->finalizable = grown;
    finalization->finalizable_capacity = capacity;
    return IRON_TRUE;
}

void iron_gc_finalization_register(iron_gc_t *gc, void *object)
{
    struct iron_gc_finalization *finalization = gc->finalization;

    finalization->finalizable[finalization->finalizable_count++] = object;
}

/* Makes the ready queue hold every object that can be queued by the coming collection, so moving them to it never
 * allocates during the collection. */
static iron_bool gc_finalization_reserve_ready(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_size needed;
    iron_size capacity;
    iron_size index;
    void **ready;

    needed = finalization->ready_count + finalization->finalizable_count;
    if (needed <= finalization->ready_capacity) {
        return IRON_TRUE;
    }
    capacity = gc_finalization_grown_capacity(finalization->ready_capacity, needed);
    ready = capacity != 0 ? (void **)iron_alloc(gc->allocator, capacity * sizeof(void *)) : NULL;
    if (!ready) {
        return IRON_FALSE;
    }
    for (index = 0; index < finalization->ready_count; index++) {
        ready[index] = finalization->ready[(finalization->ready_head + index) % finalization->ready_capacity];
    }
    if (finalization->ready) {
        iron_free(gc->allocator, finalization->ready, finalization->ready_capacity * sizeof(void *));
    }
    finalization->ready = ready;
    finalization->ready_capacity = capacity;
    finalization->ready_head = 0;
    return IRON_TRUE;
}

void iron_gc_finalization_prepare(iron_gc_t *gc)
{
    if (gc->finalization) {
        gc->finalization->keep_all = !gc_finalization_reserve_ready(gc);
    }
}

void iron_gc_finalization_mark_roots(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_size index;

    if (!finalization) {
        return;
    }
    for (index = 0; index < finalization->ready_count; index++) {
        iron_gc_mark(gc, finalization->ready[(finalization->ready_head + index) % finalization->ready_capacity]);
    }
    iron_gc_mark(gc, finalization->running);
    if (finalization->keep_all) {
        IRON_WARN_GC("No memory for the finalization queue: this collection keeps every finalizable object");
        for (index = 0; index < finalization->finalizable_count; index++) {
            iron_gc_mark(gc, finalization->finalizable[index]);
        }
    }
}

void iron_gc_finalization_scan(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_size first_queued;
    iron_size kept = 0;
    iron_size index;

    if (!finalization || finalization->keep_all) {
        return;
    }
    /* Every unreachable registered object is queued before any is marked from, so objects reachable only from other
     * finalizable objects are queued in the same collection, as on .NET. */
    first_queued = finalization->ready_count;
    for (index = 0; index < finalization->finalizable_count; index++) {
        void *object = finalization->finalizable[index];

        if (!iron_gc_object_is_unmarked(gc, object)) {
            finalization->finalizable[kept++] = object;
        } else if (iron_gc_take_finalize_suppressed(object)) {
            continue;
        } else {
            finalization->ready[(finalization->ready_head + finalization->ready_count) % finalization->ready_capacity] = object;
            finalization->ready_count++;
        }
    }
    finalization->finalizable_count = kept;
    for (index = first_queued; index < finalization->ready_count; index++) {
        iron_gc_mark(gc, finalization->ready[(finalization->ready_head + index) % finalization->ready_capacity]);
    }
}

/* Runs the finalizer of each queued object, under the execution lock, until stop is set; waits without the execution
 * lock while the queue is empty. */
static void gc_finalizer_thread(iron_thread_context_t *thread, void *argument)
{
    iron_gc_t *gc = (iron_gc_t *)argument;
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_exec_context_t *ctx = gc->exec_ctx;
    iron_bool acquired = iron_exec_enter_execution_as(thread);

    for (;;) {
        iron_runtime_method_t *finalizer;
        iron_stack_value_t argument_value;
        iron_stack_value_t result_value;
        iron_result_t result;
        iron_bool stop;
        void *object;

        iron_mutex_lock(&finalization->mutex);
        stop = finalization->stop;
        if (!stop && finalization->ready_count == 0) {
            iron_bool suspended;

            finalization->idle_generation++;
            iron_cond_broadcast(&finalization->idle);
            suspended = iron_exec_suspend_execution(ctx);
            while (!finalization->signaled && !finalization->stop) {
                iron_cond_wait(&finalization->work, &finalization->mutex);
            }
            finalization->signaled = IRON_FALSE;
            iron_mutex_unlock(&finalization->mutex);
            iron_exec_resume_execution(ctx, suspended);
            continue;
        }
        iron_mutex_unlock(&finalization->mutex);
        if (stop) {
            break;
        }

        object = finalization->ready[finalization->ready_head];
        finalization->ready_head = (finalization->ready_head + 1) % finalization->ready_capacity;
        finalization->ready_count--;
        /* .NET skips an object suppressed after it was queued (examples/FinalizerThreadTest.cs). */
        if (iron_gc_take_finalize_suppressed(object)) {
            continue;
        }
        finalizer = iron_gc_type_finalizer(gc, iron_gc_get_type(object));
        if (!finalizer) {
            continue;
        }
        finalization->running = object;
        memset(&argument_value, 0, sizeof(argument_value));
        argument_value.type = IRON_VAL_OBJ;
        argument_value.value.obj = object;
        memset(&result_value, 0, sizeof(result_value));
        result = iron_exec_method(ctx, finalizer, &argument_value, 1, &result_value);
        finalization->running = NULL;
        gc->stats.finalized_count++;
        if (result.error == IRON_ERR_EXCEPTION && thread->exception_state.current_exception) {
            iron_exec_fail_unhandled(thread, thread->exception_state.current_exception);
        }
        if (!IRON_RESULT_OK(result)) {
            IRON_ERROR_GC("Finalizer %s failed: %s", finalizer->name, result.message ? result.message : "unknown execution error");
        }
    }
    iron_exec_leave_execution_as(thread, acquired);
}

/* Starts the finalizer thread unless it runs or finalization stopped; IRON_FALSE when it does not run. Under the
 * execution lock, outside any collection. */
static iron_bool gc_finalizer_ensure_started(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;
    iron_result_t result;

    if (finalization->thread) {
        return IRON_TRUE;
    }
    if (finalization->stop) {
        return IRON_FALSE;
    }
    result = iron_exec_start_runtime_thread(gc->exec_ctx, gc_finalizer_thread, gc, &finalization->thread);
    if (!IRON_RESULT_OK(result)) {
        IRON_WARN_GC("The finalizer thread could not start (%s); queued objects wait for the next collection",
                     result.message ? result.message : "unknown error");
        finalization->thread = NULL;
        return IRON_FALSE;
    }
    return IRON_TRUE;
}

void iron_gc_finalization_after_collection(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization = gc->finalization;

    if (!finalization || finalization->ready_count == 0 || !gc_finalizer_ensure_started(gc)) {
        return;
    }
    iron_mutex_lock(&finalization->mutex);
    finalization->signaled = IRON_TRUE;
    iron_cond_signal(&finalization->work);
    iron_mutex_unlock(&finalization->mutex);
}

void iron_gc_wait_for_pending_finalizers(iron_gc_t *gc)
{
    struct iron_gc_finalization *finalization;
    iron_exec_context_t *ctx;

    if (!gc || !(finalization = gc->finalization)) {
        return;
    }
    ctx = gc->exec_ctx;
    /* .NET returns at once when a finalizer waits (examples/FinalizerThreadTest.cs). */
    if (finalization->thread && iron_exec_get_current_thread(ctx) == finalization->thread) {
        return;
    }
    while ((finalization->ready_count != 0 || finalization->running) && gc_finalizer_ensure_started(gc)) {
        iron_bool suspended;
        iron_u64 generation;

        iron_mutex_lock(&finalization->mutex);
        if (finalization->stop) {
            iron_mutex_unlock(&finalization->mutex);
            return;
        }
        generation = finalization->idle_generation;
        suspended = iron_exec_suspend_execution(ctx);
        while (finalization->idle_generation == generation) {
            iron_cond_wait(&finalization->idle, &finalization->mutex);
        }
        iron_mutex_unlock(&finalization->mutex);
        iron_exec_resume_execution(ctx, suspended);
    }
}

iron_bool iron_gc_finalizer_stop(iron_gc_t *gc, iron_bool wait)
{
    struct iron_gc_finalization *finalization;
    iron_thread_context_t *thread;
    iron_bool acquired;
    iron_bool busy;

    if (!gc || !(finalization = gc->finalization)) {
        return IRON_TRUE;
    }
    acquired = iron_exec_enter_execution(gc->exec_ctx);
    iron_mutex_lock(&finalization->mutex);
    finalization->stop = IRON_TRUE;
    finalization->idle_generation++;
    iron_cond_broadcast(&finalization->work);
    iron_cond_broadcast(&finalization->idle);
    iron_mutex_unlock(&finalization->mutex);
    thread = finalization->thread;
    busy = finalization->running != NULL;
    iron_exec_leave_execution(gc->exec_ctx, acquired);
    if (!thread || (busy && !wait)) {
        return !busy || !thread;
    }
    return IRON_RESULT_OK(iron_thread_ctx_join(thread, UINT32_MAX));
}
