/*
 * IronNet CLR Interpreter
 * iron/compiler.h - Compiler-specific attributes for Microsoft Visual C (selected by the build)
 */

#ifndef IRON_COMPILER_H
#define IRON_COMPILER_H

#include <intrin.h>
#include <stdint.h>

/* MSVC has no format checking for C functions. */
#define IRON_PRINTF(format_index, first_argument)

/* An address in the current function's native stack frame. */
#define IRON_FRAME_ADDRESS() ((uintptr_t)_AddressOfReturnAddress())

/* Keeps a function out of its callers: the rare path of a hot function, so the hot path stays small. */
#define IRON_NOINLINE __declspec(noinline)

/* No label addresses: the IronIR loop dispatches with its switch (IRON_HAVE_COMPUTED_GOTO is never set). */

#endif /* IRON_COMPILER_H */
