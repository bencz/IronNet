/*
 * IronNet CLR Interpreter
 * stack_bound_unknown.c - Systems without a known way to read the stack bounds; chosen by the build
 */

#include "iron/thread.h"

iron_bool iron_thread_get_stack_low_bound(uintptr_t *low)
{
    (void)low;
    return IRON_FALSE;
}
