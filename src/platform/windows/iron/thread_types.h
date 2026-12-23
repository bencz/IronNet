/*
 * IronNet CLR Interpreter
 * iron/thread_types.h - Storage of the threading primitives on Windows (selected by the build)
 *
 * The Windows objects live inline without including <windows.h> here: SRWLOCK and CONDITION_VARIABLE are one pointer
 * each. src/platform/windows/thread.c checks these sizes.
 */

#ifndef IRON_THREAD_TYPES_H
#define IRON_THREAD_TYPES_H

#include "iron/platform.h"

typedef struct iron_thread {
    void *handle;                    /* HANDLE */
    void *state;                     /* start data shared with the thread until both sides release it */
    iron_bool joinable;
} iron_thread_t;

typedef struct iron_mutex {
    void *srwlock;                   /* SRWLOCK */
    iron_bool initialized;
} iron_mutex_t;

typedef struct iron_cond {
    void *condition_variable;        /* CONDITION_VARIABLE */
    iron_bool initialized;
} iron_cond_t;

typedef struct iron_tls_key {
    unsigned long key;               /* FLS index (DWORD) */
    iron_bool initialized;
} iron_tls_key_t;

#endif /* IRON_THREAD_TYPES_H */
