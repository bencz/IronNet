/*
 * IronNet CLR Interpreter
 * exec_internal.h - Interpreter functions shared with the run loop (exec_method.c) and the IronIR translator
 *
 * The resolvers work in the generic context and assembly of the thread's current frame and cache their results in
 * that frame's method (token_cache.h), so the translator resolves a token exactly as execution does. A translator that
 * checks a method before any frame of it exists pushes a frame record for it first (ir_check.c).
 */

#ifndef IRON_EXEC_INTERNAL_H
#define IRON_EXEC_INTERNAL_H

#include "iron/exec.h"

/* The element type an array must have exactly for ldelema of token type type without readonly. (III.4.9: "if array
 * doesn't hold elements of the required type"), NULL when ldelema checks none. As on .NET, only a reference-type token
 * is checked, so a store through the address cannot break array covariance; for a value-type token, an array of
 * another element type is unverifiable IL that .NET runs unchecked. */
static inline iron_runtime_type_t *iron_exec_ldelema_exact_type(iron_runtime_type_t *type)
{
    return type && iron_type_is_managed_reference(type) ? type : NULL;
}

/* The type a TypeDef, TypeRef or TypeSpec token names; NULL when it does not resolve. */
iron_runtime_type_t *iron_exec_resolve_type_token(iron_thread_context_t *thread, iron_token_t token);

/* The field a Field or MemberRef token names; NULL when it does not resolve. */
iron_runtime_field_t *iron_exec_resolve_field_token(iron_thread_context_t *thread, iron_token_t token);

/* The method a MethodDef, MemberRef or MethodSpec token names; NULL when it does not resolve. */
iron_runtime_method_t *iron_exec_resolve_method_token(iron_thread_context_t *thread, iron_token_t token);

/* The type a signature names at reader's position, in the current frame's generic context; NULL when it does not
 * resolve. */
iron_runtime_type_t *iron_exec_resolve_signature_type(iron_thread_context_t *thread, iron_sig_reader_t *reader);

/* Runs method, which the runtime implements without IL (II.14.6: a delegate type's constructor or Invoke), as a call
 * instruction would; IRON_ERR_NOT_IMPLEMENTED for any other runtime-implemented method. */
iron_result_t iron_exec_invoke_runtime_method(iron_exec_context_t *ctx, iron_runtime_method_t *method, iron_stack_value_t *args,
                                              iron_u32 arg_count, iron_stack_value_t *result);

/* Stores in *literal the string object of the user string token in method's assembly, interned (III.4.16) and cached
 * in method. Fails with IRON_ERR_INVALID_PROGRAM when the token names no user string and IRON_ERR_OUT_OF_MEMORY when
 * the string cannot be allocated. Can allocate, so it can collect. */
iron_result_t iron_exec_load_literal(iron_thread_context_t *thread, iron_runtime_method_t *method, iron_token_t token, void **literal);

/* Whether a box of type boxed can be unboxed as target (III.4.32, III.4.33): the same type, or an enum and its
 * underlying primitive in either direction (I.8.7). */
iron_bool iron_exec_unbox_compatible(iron_runtime_type_t *boxed, iron_runtime_type_t *target);

/* Reports the object references and managed pointers held in the IronIR frames of thread to visitor
 * (docs/design/ironir.md, section 4.4); the GC calls it for each thread it scans. */
void iron_ir_enumerate_roots(iron_thread_context_t *thread, const iron_gc_root_visitor_t *visitor);

/* The stack a thread must have left for RuntimeHelpers.TryEnsureSufficientExecutionStack to succeed: CoreCLR's
 * MinExecutionStackSize (src/coreclr/vm/threads.cpp, Thread::SetStackLimits), 128 KiB on 64-bit hosts and 64 KiB on
 * 32-bit ones, which CoreCLR asks of the native stack and its interpreter of its own stack. */
#define IRON_EXEC_SUFFICIENT_STACK ((iron_size)(sizeof(void *) == 8 ? 128u : 64u) * 1024u)

/* The native side of that margin in old-interpreter calls of the thread's native_call_bytes, whose native frames differ
 * by build (AddressSanitizer makes them about ten times larger): IRON_EXEC_SUFFICIENT_CALLS of them where the stack
 * allows, never more than half the thread's native_stack_span, and never fewer than IRON_EXEC_GUARD_CALLS, the nested
 * calls that creating and throwing InsufficientExecutionStackException after the guard fails takes with room left. */
#define IRON_EXEC_SUFFICIENT_CALLS 32u
#define IRON_EXEC_GUARD_CALLS 8u

/* Ends the process with .NET's "Stack overflow." when the native stack of thread is below its limit (its stack's low
 * bound plus a reserve), as every managed call made in C does; returns the current native stack address. */
uintptr_t iron_exec_check_native_stack(iron_thread_context_t *thread);

/* Whether IronIR frames can take bytes more of frame stack above the thread's innermost IronIR frame (the whole stack
 * when it has none) before reaching the thread's frame-stack limit; linear in the chunks above that frame. */
iron_bool iron_ir_stack_sufficient(const iron_thread_context_t *thread, iron_size bytes);

#endif /* IRON_EXEC_INTERNAL_H */
