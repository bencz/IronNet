/*
 * IronNet CLR Interpreter
 * thread.c - Threads, mutexes, condition variables and thread-local storage on POSIX systems
 */

#include "../backend.h"
#include "iron/thread.h"
#include <errno.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* The smallest stack where the system's minimum is indeterminate, as in CoreCLR's PAL (pal/src/thread/thread.cpp). */
#define THREAD_FALLBACK_STACK_MIN ((iron_size)64 << 10)

typedef struct thread_start_info {
    iron_thread_fn function;
    void *argument;
} thread_start_info_t;

static void *thread_proc(void *parameter)
{
    thread_start_info_t *info = (thread_start_info_t *)parameter;
    iron_thread_fn function = info->function;
    void *argument = info->argument;

    free(info);
    return function(argument);
}

/* size rounded up to a multiple of page; 0 when that overflows. */
static iron_size round_up_to_page(iron_size size, iron_size page)
{
    return size > (iron_size)-1 - (page - 1u) ? 0 : (size + page - 1u) / page * page;
}

/* stack_size rounded up to the page size, then raised to the system's minimum, which pthread_attr_setstacksize rejects
 * sizes below (and some systems sizes that are not page multiples); 0 when the rounding overflows. */
static iron_size thread_stack_size(iron_size stack_size)
{
    iron_size page = iron_platform_query_page_size();
    long system_minimum = sysconf(_SC_THREAD_STACK_MIN);
    iron_size minimum;

    if (page == 0) {
        return 0;
    }
    stack_size = round_up_to_page(stack_size, page);
    minimum = round_up_to_page(system_minimum > 0 ? (iron_size)system_minimum : THREAD_FALLBACK_STACK_MIN, page);
    return stack_size != 0 && stack_size < minimum ? minimum : stack_size;
}

iron_result_t iron_thread_start(iron_thread_t *thread, iron_thread_fn fn, void *arg, iron_size stack_size)
{
    thread_start_info_t *info;
    pthread_attr_t attributes;
    int created;

    if (!thread || !fn) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid thread or entry point");
    }
    if (stack_size != 0 && (stack_size = thread_stack_size(stack_size)) == 0) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Thread stack size out of range");
    }

    memset(thread, 0, sizeof(*thread));
    info = (thread_start_info_t *)malloc(sizeof(*info));
    if (!info) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate thread start data");
    }

    info->function = fn;
    info->argument = arg;
    if (pthread_attr_init(&attributes) != 0) {
        free(info);
        return IRON_ERROR(IRON_ERR_THREAD_CREATE, "pthread_attr_init failed");
    }
    created = stack_size != 0 ? pthread_attr_setstacksize(&attributes, stack_size) : 0;
    if (created == 0) {
        created = pthread_create(&thread->handle, &attributes, thread_proc, info);
    }
    pthread_attr_destroy(&attributes);
    if (created != 0) {
        free(info);
        return IRON_ERROR(IRON_ERR_THREAD_CREATE, "pthread_create failed");
    }

    thread->joinable = IRON_TRUE;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_join(iron_thread_t *thread, void **result)
{
    void *thread_result;

    if (!thread || !thread->joinable) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "Thread is not joinable");
    }
    if (pthread_join(thread->handle, &thread_result) != 0) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "pthread_join failed");
    }

    thread->joinable = IRON_FALSE;
    if (result) {
        *result = thread_result;
    }
    return IRON_SUCCESS;
}

iron_result_t iron_thread_detach(iron_thread_t *thread)
{
    if (!thread || !thread->joinable) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "Thread is not joinable");
    }
    if (pthread_detach(thread->handle) != 0) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "pthread_detach failed");
    }
    thread->joinable = IRON_FALSE;
    return IRON_SUCCESS;
}

void iron_thread_sleep(iron_u32 ms)
{
    struct timespec requested;
    struct timespec remaining;

    requested.tv_sec = (time_t)(ms / 1000);
    requested.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&requested, &remaining) != 0 && errno == EINTR) {
        requested = remaining;
    }
}

void iron_thread_yield(void)
{
    (void)sched_yield();
}

iron_result_t iron_mutex_init(iron_mutex_t *mutex)
{
    if (!mutex) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "mutex is NULL");
    }

    memset(mutex, 0, sizeof(*mutex));
    if (pthread_mutex_init(&mutex->handle, NULL) != 0) {
        return IRON_ERROR(IRON_ERR_MUTEX_ERROR, "pthread_mutex_init failed");
    }
    mutex->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_mutex_destroy(iron_mutex_t *mutex)
{
    if (mutex && mutex->initialized) {
        pthread_mutex_destroy(&mutex->handle);
        mutex->initialized = IRON_FALSE;
    }
}

void iron_mutex_lock(iron_mutex_t *mutex)
{
    pthread_mutex_lock(&mutex->handle);
}

void iron_mutex_unlock(iron_mutex_t *mutex)
{
    pthread_mutex_unlock(&mutex->handle);
}

iron_result_t iron_cond_init(iron_cond_t *cond)
{
    if (!cond) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "condition variable is NULL");
    }

    memset(cond, 0, sizeof(*cond));
    if (pthread_cond_init(&cond->handle, NULL) != 0) {
        return IRON_ERROR(IRON_ERR_MUTEX_ERROR, "pthread_cond_init failed");
    }
    cond->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_cond_destroy(iron_cond_t *cond)
{
    if (cond && cond->initialized) {
        pthread_cond_destroy(&cond->handle);
        cond->initialized = IRON_FALSE;
    }
}

void iron_cond_wait(iron_cond_t *cond, iron_mutex_t *mutex)
{
    pthread_cond_wait(&cond->handle, &mutex->handle);
}

iron_bool iron_cond_timedwait(iron_cond_t *cond, iron_mutex_t *mutex, iron_u32 timeout_ms)
{
    struct timespec deadline;

    if (clock_gettime(CLOCK_REALTIME, &deadline) != 0) {
        return IRON_FALSE;
    }

    deadline.tv_sec += (time_t)(timeout_ms / 1000);
    deadline.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }

    return pthread_cond_timedwait(&cond->handle, &mutex->handle, &deadline) == 0;
}

void iron_cond_signal(iron_cond_t *cond)
{
    pthread_cond_signal(&cond->handle);
}

void iron_cond_broadcast(iron_cond_t *cond)
{
    pthread_cond_broadcast(&cond->handle);
}

iron_result_t iron_tls_create(iron_tls_key_t *key)
{
    if (!key) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "TLS key is NULL");
    }

    memset(key, 0, sizeof(*key));
    if (pthread_key_create(&key->key, NULL) != 0) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "pthread_key_create failed");
    }
    key->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_tls_destroy(iron_tls_key_t *key)
{
    if (key && key->initialized) {
        pthread_key_delete(key->key);
        key->initialized = IRON_FALSE;
    }
}

void *iron_tls_get(iron_tls_key_t *key)
{
    return key && key->initialized ? pthread_getspecific(key->key) : NULL;
}

void iron_tls_set(iron_tls_key_t *key, void *value)
{
    if (key && key->initialized) {
        pthread_setspecific(key->key, value);
    }
}
