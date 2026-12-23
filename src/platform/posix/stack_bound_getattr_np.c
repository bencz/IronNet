/*
 * IronNet CLR Interpreter
 * stack_bound_getattr_np.c - Stack bounds through pthread_getattr_np (glibc, musl, Android); chosen by the build
 */

#include "iron/thread.h"

iron_bool iron_thread_get_stack_low_bound(uintptr_t *low)
{
    pthread_attr_t attributes;
    void *address;
    size_t size;
    int status;

    if (!low || pthread_getattr_np(pthread_self(), &attributes) != 0) {
        return IRON_FALSE;
    }
    status = pthread_attr_getstack(&attributes, &address, &size);
    pthread_attr_destroy(&attributes);
    if (status != 0) {
        return IRON_FALSE;
    }
    *low = (uintptr_t)address;
    return IRON_TRUE;
}
