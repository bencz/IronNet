/*
 * IronNet CLR Interpreter
 * thread.c - Threads, mutexes, condition variables and thread-local storage on Windows
 */

#include <windows.h>
#include "iron/thread.h"
#include <stdlib.h>
#include <string.h>

/* iron/thread_types.h stores the Windows objects without including <windows.h>; these hold its sizes to the truth. */
_Static_assert(sizeof(SRWLOCK) <= sizeof(((iron_mutex_t *)0)->srwlock), "SRWLOCK does not fit iron_mutex_t");
_Static_assert(sizeof(CONDITION_VARIABLE) <= sizeof(((iron_cond_t *)0)->condition_variable), "CONDITION_VARIABLE does not fit iron_cond_t");
_Static_assert(sizeof(DWORD) == sizeof(unsigned long), "DWORD is not unsigned long");

#define SRW(mutex) ((SRWLOCK *)&(mutex)->srwlock)
#define CONDITION(cond) ((CONDITION_VARIABLE *)&(cond)->condition_variable)

/* Start data shared by the thread and its joiner; the last of the two to finish frees it. */
typedef struct thread_shared_state {
    iron_thread_fn function;
    void *argument;
    void *result;
    volatile LONG references;
} thread_shared_state_t;

static void release_thread_state(thread_shared_state_t *state)
{
    if (InterlockedDecrement(&state->references) == 0) {
        free(state);
    }
}

static DWORD WINAPI thread_proc(LPVOID parameter)
{
    thread_shared_state_t *state = (thread_shared_state_t *)parameter;

    state->result = state->function(state->argument);
    release_thread_state(state);
    return 0;
}

iron_result_t iron_thread_start(iron_thread_t *thread, iron_thread_fn fn, void *arg, iron_size stack_size)
{
    thread_shared_state_t *state;
    SYSTEM_INFO info;

    if (!thread || !fn) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid thread or entry point");
    }
    /* With STACK_SIZE_PARAM_IS_A_RESERVATION, stack_size is the stack's reservation and the commit stays the
     * executable's default (learn.microsoft.com, "Thread Stack Size"). The system rounds the reservation up: a size
     * whose rounding to the allocation granularity would overflow is refused here. */
    GetSystemInfo(&info);
    if (stack_size > (iron_size)-1 - (info.dwAllocationGranularity - 1u)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Thread stack size out of range");
    }

    memset(thread, 0, sizeof(*thread));
    state = (thread_shared_state_t *)malloc(sizeof(*state));
    if (!state) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate thread start data");
    }

    state->function = fn;
    state->argument = arg;
    state->result = NULL;
    state->references = 2;
    thread->handle = CreateThread(NULL, stack_size, thread_proc, state, stack_size != 0 ? STACK_SIZE_PARAM_IS_A_RESERVATION : 0, NULL);
    if (!thread->handle) {
        free(state);
        return IRON_ERROR(IRON_ERR_THREAD_CREATE, "CreateThread failed");
    }

    thread->state = state;
    thread->joinable = IRON_TRUE;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_join(iron_thread_t *thread, void **result)
{
    thread_shared_state_t *state;

    if (!thread || !thread->joinable || !thread->handle) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "Thread is not joinable");
    }
    if (WaitForSingleObject((HANDLE)thread->handle, INFINITE) != WAIT_OBJECT_0) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "WaitForSingleObject failed");
    }

    state = (thread_shared_state_t *)thread->state;
    if (result) {
        *result = state->result;
    }
    CloseHandle((HANDLE)thread->handle);
    release_thread_state(state);
    thread->handle = NULL;
    thread->state = NULL;
    thread->joinable = IRON_FALSE;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_detach(iron_thread_t *thread)
{
    if (!thread || !thread->joinable || !thread->handle) {
        return IRON_ERROR(IRON_ERR_THREAD_JOIN, "Thread is not joinable");
    }
    /* The thread object lives on until the thread ends; the start data goes with the last of the two references. */
    CloseHandle((HANDLE)thread->handle);
    release_thread_state((thread_shared_state_t *)thread->state);
    thread->handle = NULL;
    thread->state = NULL;
    thread->joinable = IRON_FALSE;
    return IRON_SUCCESS;
}

void iron_thread_sleep(iron_u32 ms)
{
    Sleep(ms);
}

void iron_thread_yield(void)
{
    (void)SwitchToThread();
}

iron_bool iron_thread_get_stack_low_bound(uintptr_t *low)
{
    MEMORY_BASIC_INFORMATION region;

    /* The region holding the current frame belongs to this thread's stack reservation, which starts at AllocationBase. */
    if (!low || VirtualQuery((LPCVOID)iron_thread_stack_address(), &region, sizeof(region)) == 0) {
        return IRON_FALSE;
    }
    *low = (uintptr_t)region.AllocationBase;
    return IRON_TRUE;
}

iron_result_t iron_mutex_init(iron_mutex_t *mutex)
{
    if (!mutex) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "mutex is NULL");
    }

    memset(mutex, 0, sizeof(*mutex));
    InitializeSRWLock(SRW(mutex));
    mutex->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_mutex_destroy(iron_mutex_t *mutex)
{
    if (mutex) {
        mutex->initialized = IRON_FALSE;
    }
}

void iron_mutex_lock(iron_mutex_t *mutex)
{
    AcquireSRWLockExclusive(SRW(mutex));
}

void iron_mutex_unlock(iron_mutex_t *mutex)
{
    ReleaseSRWLockExclusive(SRW(mutex));
}

iron_result_t iron_cond_init(iron_cond_t *cond)
{
    if (!cond) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "condition variable is NULL");
    }

    memset(cond, 0, sizeof(*cond));
    InitializeConditionVariable(CONDITION(cond));
    cond->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_cond_destroy(iron_cond_t *cond)
{
    if (cond) {
        cond->initialized = IRON_FALSE;
    }
}

void iron_cond_wait(iron_cond_t *cond, iron_mutex_t *mutex)
{
    SleepConditionVariableSRW(CONDITION(cond), SRW(mutex), INFINITE, 0);
}

iron_bool iron_cond_timedwait(iron_cond_t *cond, iron_mutex_t *mutex, iron_u32 timeout_ms)
{
    return SleepConditionVariableSRW(CONDITION(cond), SRW(mutex), timeout_ms, 0) != 0;
}

void iron_cond_signal(iron_cond_t *cond)
{
    WakeConditionVariable(CONDITION(cond));
}

void iron_cond_broadcast(iron_cond_t *cond)
{
    WakeAllConditionVariable(CONDITION(cond));
}

iron_result_t iron_tls_create(iron_tls_key_t *key)
{
    DWORD index;

    if (!key) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "TLS key is NULL");
    }

    memset(key, 0, sizeof(*key));
    index = FlsAlloc(NULL);
    if (index == FLS_OUT_OF_INDEXES) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "FlsAlloc failed");
    }
    key->key = index;
    key->initialized = IRON_TRUE;
    return IRON_SUCCESS;
}

void iron_tls_destroy(iron_tls_key_t *key)
{
    if (key && key->initialized) {
        FlsFree(key->key);
        key->initialized = IRON_FALSE;
    }
}

void *iron_tls_get(iron_tls_key_t *key)
{
    return key && key->initialized ? FlsGetValue(key->key) : NULL;
}

void iron_tls_set(iron_tls_key_t *key, void *value)
{
    if (key && key->initialized) {
        FlsSetValue(key->key, value);
    }
}
