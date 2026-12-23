/*
 * IronNet CLR Interpreter
 * exec_internal.h - Token resolution of the interpreter, shared with the IronIR translator (src/runtime/ir)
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

#endif /* IRON_EXEC_INTERNAL_H */
