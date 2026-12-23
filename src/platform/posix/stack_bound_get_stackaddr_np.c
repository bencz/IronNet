/*
 * IronNet CLR Interpreter
 * stack_bound_get_stackaddr_np.c - Stack bounds through pthread_get_stackaddr_np (macOS); chosen by the build
 */

#include "iron/thread.h"

iron_bool iron_thread_get_stack_low_bound(uintptr_t *low)
{
    pthread_t self;

    if (!low) {
        return IRON_FALSE;
    }
    /* pthread_get_stackaddr_np returns the high end of the stack. */
    self = pthread_self();
    *low = (uintptr_t)pthread_get_stackaddr_np(self) - (uintptr_t)pthread_get_stacksize_np(self);
    return IRON_TRUE;
}
