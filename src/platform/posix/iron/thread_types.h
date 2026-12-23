/*
 * IronNet CLR Interpreter
 * iron/thread_types.h - Storage of the threading primitives on POSIX systems (selected by the build)
 */

#ifndef IRON_THREAD_TYPES_H
#define IRON_THREAD_TYPES_H

#include <pthread.h>

#include "iron/platform.h"

typedef struct iron_thread {
    pthread_t handle;
    iron_bool joinable;
} iron_thread_t;

typedef struct iron_mutex {
    pthread_mutex_t handle;
    iron_bool initialized;
} iron_mutex_t;

typedef struct iron_cond {
    pthread_cond_t handle;
    iron_bool initialized;
} iron_cond_t;

typedef struct iron_tls_key {
    pthread_key_t key;
    iron_bool initialized;
} iron_tls_key_t;

#endif /* IRON_THREAD_TYPES_H */
