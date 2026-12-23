/*
 * IronNet CLR Interpreter
 * iron/atomic.h - Atomic operations for GCC and Clang (selected by the build)
 *
 * Every operation is sequentially consistent and inlined. 64-bit operations on 32-bit targets may become calls into
 * libatomic, which cmake/IronAtomics.cmake links when needed.
 */

#ifndef IRON_ATOMIC_H
#define IRON_ATOMIC_H

#include "iron/platform.h"

static inline void iron_atomic_fence_seq_cst(void)
{
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static inline iron_i32 iron_atomic_load_i32(const volatile iron_i32 *ptr)
{
    return __atomic_load_n(ptr, __ATOMIC_SEQ_CST);
}

static inline void iron_atomic_store_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    __atomic_store_n(ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_i32 iron_atomic_exchange_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    return __atomic_exchange_n(ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_bool iron_atomic_cas_i32(volatile iron_i32 *ptr, iron_i32 expected, iron_i32 desired)
{
    return __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

/* The add, increment and decrement operations return the value before the change. */
static inline iron_i32 iron_atomic_add_i32(volatile iron_i32 *ptr, iron_i32 value)
{
    return __atomic_fetch_add(ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_i32 iron_atomic_inc_i32(volatile iron_i32 *ptr)
{
    return __atomic_fetch_add(ptr, 1, __ATOMIC_SEQ_CST);
}

static inline iron_i32 iron_atomic_dec_i32(volatile iron_i32 *ptr)
{
    return __atomic_fetch_sub(ptr, 1, __ATOMIC_SEQ_CST);
}

static inline void *iron_atomic_load_ptr(void *const volatile *ptr)
{
    return __atomic_load_n(ptr, __ATOMIC_SEQ_CST);
}

static inline void *iron_atomic_exchange_ptr(void *volatile *ptr, void *value)
{
    return __atomic_exchange_n(ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_bool iron_atomic_cas_ptr(void *volatile *ptr, void *expected, void *desired)
{
    return __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

/* The 64-bit operations expect 8-aligned storage, as the runtime lays out int64 fields, statics, array elements and
 * stack slots; the aligned type tells the compiler so, and 32-bit targets get the inline instruction instead of a
 * libatomic call. A field placed off that alignment by explicit layout (Pack=1, FieldOffset) still works on x86, whose
 * 8-byte compare-exchange accepts any address; on CPUs that require alignment for it (ARMv7 ldrexd) it would fault. */
typedef iron_i64 iron_atomic_i64_storage __attribute__((aligned(8)));

static inline iron_i64 iron_atomic_load_i64(const volatile iron_i64 *ptr)
{
    return __atomic_load_n((const volatile iron_atomic_i64_storage *)ptr, __ATOMIC_SEQ_CST);
}

static inline void iron_atomic_store_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    __atomic_store_n((volatile iron_atomic_i64_storage *)ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_i64 iron_atomic_exchange_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    return __atomic_exchange_n((volatile iron_atomic_i64_storage *)ptr, value, __ATOMIC_SEQ_CST);
}

static inline iron_bool iron_atomic_cas_i64(volatile iron_i64 *ptr, iron_i64 expected, iron_i64 desired)
{
    return __atomic_compare_exchange_n((volatile iron_atomic_i64_storage *)ptr, &expected, desired, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
}

static inline iron_i64 iron_atomic_add_i64(volatile iron_i64 *ptr, iron_i64 value)
{
    return __atomic_fetch_add((volatile iron_atomic_i64_storage *)ptr, value, __ATOMIC_SEQ_CST);
}

#endif /* IRON_ATOMIC_H */
