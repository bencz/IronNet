/*
 * IronNet CLR Interpreter
 * atomic.c - Atomic operations for Microsoft Visual C, with the Windows Interlocked functions
 */

#include "iron/atomic.h"
#include <windows.h>

void iron_atomic_fence_seq_cst(void)
{
    MemoryBarrier();
}

iron_i32 iron_atomic_load_i32(const volatile iron_i32 *ptr)
{
    return InterlockedCompareExchange((volatile LONG *)ptr, 0, 0);
}

void iron_atomic_store_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    InterlockedExchange((volatile LONG *)ptr, value);
}

iron_i32 iron_atomic_exchange_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    return InterlockedExchange((volatile LONG *)ptr, value);
}

iron_bool iron_atomic_cas_i32(volatile iron_i32 *ptr, iron_i32 expected, iron_i32 desired)
{
    return InterlockedCompareExchange((volatile LONG *)ptr, desired, expected) == expected;
}

iron_i32 iron_atomic_add_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    return InterlockedExchangeAdd((volatile LONG *)ptr, value);
}

iron_i32 iron_atomic_inc_i32(volatile iron_i32 *ptr)
{
    return InterlockedIncrement((volatile LONG *)ptr) - 1;
}

iron_i32 iron_atomic_dec_i32(volatile iron_i32 *ptr)
{
    return InterlockedDecrement((volatile LONG *)ptr) + 1;
}

void *iron_atomic_load_ptr(void *const volatile *ptr)
{
    return InterlockedCompareExchangePointer((void *volatile *)ptr, NULL, NULL);
}

void *iron_atomic_exchange_ptr(void *volatile *ptr, void *value)
{
    return InterlockedExchangePointer(ptr, value);
}

iron_bool iron_atomic_cas_ptr(void *volatile *ptr, void *expected, void *desired)
{
    return InterlockedCompareExchangePointer(ptr, desired, expected) == expected;
}

iron_i64 iron_atomic_load_i64(const volatile iron_i64 *ptr)
{
    return InterlockedCompareExchange64((volatile LONG64 *)ptr, 0, 0);
}

void iron_atomic_store_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    InterlockedExchange64((volatile LONG64 *)ptr, value);
}

iron_i64 iron_atomic_exchange_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    return InterlockedExchange64((volatile LONG64 *)ptr, value);
}

iron_bool iron_atomic_cas_i64(volatile iron_i64 *ptr, iron_i64 expected, iron_i64 desired)
{
    return InterlockedCompareExchange64((volatile LONG64 *)ptr, desired, expected) == expected;
}

iron_i64 iron_atomic_add_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    return InterlockedExchangeAdd64((volatile LONG64 *)ptr, value);
}
