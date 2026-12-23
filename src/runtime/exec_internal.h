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

#endif /* IRON_EXEC_INTERNAL_H */
