/*
 * IronNet CLR Interpreter
 * iron/atomic.h - Atomic operations for Microsoft Visual C (selected by the build)
 *
 * Implemented in src/platform/msvc/atomic.c with the Windows Interlocked functions; every operation is sequentially
 * consistent. The add, increment and decrement operations return the value before the change.
 */

#ifndef IRON_ATOMIC_H
#define IRON_ATOMIC_H

#include "iron/platform.h"

IRON_API void iron_atomic_fence_seq_cst(void);
IRON_API iron_i32 iron_atomic_load_i32(const volatile iron_i32 *ptr);
IRON_API void iron_atomic_store_i32(volatile iron_i32 *ptr, iron_i32 value);
IRON_API iron_i32 iron_atomic_exchange_i32(volatile iron_i32 *ptr, iron_i32 value);
IRON_API iron_bool iron_atomic_cas_i32(volatile iron_i32 *ptr, iron_i32 expected, iron_i32 desired);
IRON_API iron_i32 iron_atomic_add_i32(volatile iron_i32 *ptr, iron_i32 value);
IRON_API iron_i32 iron_atomic_inc_i32(volatile iron_i32 *ptr);
IRON_API iron_i32 iron_atomic_dec_i32(volatile iron_i32 *ptr);
IRON_API void *iron_atomic_load_ptr(void *const volatile *ptr);
IRON_API void *iron_atomic_exchange_ptr(void *volatile *ptr, void *value);
IRON_API iron_bool iron_atomic_cas_ptr(void *volatile *ptr, void *expected, void *desired);
IRON_API iron_i64 iron_atomic_load_i64(const volatile iron_i64 *ptr);
IRON_API void iron_atomic_store_i64(volatile iron_i64 *ptr, iron_i64 value);
IRON_API iron_i64 iron_atomic_exchange_i64(volatile iron_i64 *ptr, iron_i64 value);
IRON_API iron_bool iron_atomic_cas_i64(volatile iron_i64 *ptr, iron_i64 expected, iron_i64 desired);
IRON_API iron_i64 iron_atomic_add_i64(volatile iron_i64 *ptr, iron_i64 value);

#endif /* IRON_ATOMIC_H */
