/*
 * IronNet CLR Interpreter
 * thread.h - Threads, mutexes, condition variables, thread-local storage and atomics
 *
 * The storage of each primitive comes from the operating-system backend (iron/thread_types.h) and the atomics from the
 * compiler backend (iron/atomic.h); the build selects both.
 */

#ifndef IRON_THREAD_H
#define IRON_THREAD_H

#include "iron/platform.h"
#include "iron/types.h"
#include "iron/thread_types.h"
#include "iron/atomic.h"

typedef void *(*iron_thread_fn)(void *arg);

/* Starts a joinable thread running fn(arg) on a stack of at least stack_size bytes, rounded up by the backend to the
 * page size and to the platform's minimum; 0 gives the platform's default size. IRON_ERR_INVALID_ARGUMENT when the
 * rounding overflows. */
IRON_API iron_result_t iron_thread_start(iron_thread_t *thread, iron_thread_fn fn, void *arg, iron_size stack_size);

/* Waits for a joinable thread and receives what its function returned. */
IRON_API iron_result_t iron_thread_join(iron_thread_t *thread, void **result);

/* Gives up joining a joinable thread: the system releases it when it ends, running or ended already. It cannot be
 * joined afterwards. */
IRON_API iron_result_t iron_thread_detach(iron_thread_t *thread);

IRON_API void iron_thread_sleep(iron_u32 ms);
/* Gives the processor to another ready thread, if there is one. */
IRON_API void iron_thread_yield(void);

/* Lowest address of the calling thread's stack (stacks grow downward on every supported architecture); IRON_FALSE when
 * the platform cannot tell. */
IRON_API iron_bool iron_thread_get_stack_low_bound(uintptr_t *low);

/* An address in the native stack frame of the caller. */
static inline uintptr_t iron_thread_stack_address(void)
{
    return IRON_FRAME_ADDRESS();
}

IRON_API iron_result_t iron_mutex_init(iron_mutex_t *mutex);
IRON_API void iron_mutex_destroy(iron_mutex_t *mutex);
IRON_API void iron_mutex_lock(iron_mutex_t *mutex);
IRON_API void iron_mutex_unlock(iron_mutex_t *mutex);


IRON_API iron_result_t iron_cond_init(iron_cond_t *cond);
IRON_API void iron_cond_destroy(iron_cond_t *cond);
IRON_API void iron_cond_wait(iron_cond_t *cond, iron_mutex_t *mutex);
/* IRON_FALSE when the timeout elapsed (or the wait failed) before a signal. */
IRON_API iron_bool iron_cond_timedwait(iron_cond_t *cond, iron_mutex_t *mutex, iron_u32 timeout_ms);
IRON_API void iron_cond_signal(iron_cond_t *cond);
IRON_API void iron_cond_broadcast(iron_cond_t *cond);

IRON_API iron_result_t iron_tls_create(iron_tls_key_t *key);
IRON_API void iron_tls_destroy(iron_tls_key_t *key);
IRON_API void *iron_tls_get(iron_tls_key_t *key);
IRON_API void iron_tls_set(iron_tls_key_t *key, void *value);

#endif /* IRON_THREAD_H */
