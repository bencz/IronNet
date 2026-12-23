/*
 * IronNet CLR Interpreter
 * iron/compiler.h - Compiler-specific attributes for GCC and Clang (selected by the build)
 */

#ifndef IRON_COMPILER_H
#define IRON_COMPILER_H

#include <stdint.h>

/* Checks a printf-style format string against its arguments (1-based parameter positions). */
#define IRON_PRINTF(format_index, first_argument) __attribute__((format(printf, format_index, first_argument)))

/* An address in the current function's native stack frame; unlike the address of a local, sanitizers cannot move it to
 * a heap-allocated fake stack. */
#define IRON_FRAME_ADDRESS() ((uintptr_t)__builtin_frame_address(0))

#endif /* IRON_COMPILER_H */
