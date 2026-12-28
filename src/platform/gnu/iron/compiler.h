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

/* Keeps a function out of its callers: the rare path of a hot function, so the hot path stays small. */
#define IRON_NOINLINE __attribute__((noinline))

/* Label addresses and the jump to one: the token-threaded dispatch of the IronIR loop (docs/design/ironir.md, 12.1).
 * __extension__ marks the GNU extensions as intended under -Wpedantic. Used only when the configure check
 * IRON_HAVE_COMPUTED_GOTO (cmake/IronPlatform.cmake) compiled these macros without a diagnostic. */
#define IRON_LABEL_ADDRESS(label) (__extension__ &&label)
#define IRON_GOTO_ADDRESS(address) __extension__ ({ goto *(address); })

#endif /* IRON_COMPILER_H */
