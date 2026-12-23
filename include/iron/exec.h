/*
 * IronNet CLR Interpreter
 * exec.h - Execution engine and IL interpreter
 * 
 * Defines:
 * - Execution context and thread context
 * - Stack frames and evaluation stack
 * - IL interpreter loop
 * - Exception handling
 * 
 * C11, with compiler-specific code behind portability wrappers
 */

#ifndef IRON_EXEC_H
#define IRON_EXEC_H

#include "platform.h"
#include "types.h"
#include "forward.h"
#include "memory.h"
#include "runtime.h"
#include "opcodes.h"
#include "gc.h"

/* ============================================================================
 * Evaluation Stack
 * ============================================================================ */

/* Evaluation stack slots per thread, shared by all of its frames. */
#define IRON_EVAL_STACK_CAPACITY 16384

/* The longest array .NET creates (System.Array.MaxLength, 2,147,483,591 on .NET 10); a longer one raises
 * OutOfMemoryException "Array dimensions exceeded supported range.". */
#define IRON_ARRAY_MAX_LENGTH 0x7FFFFFC7u

/* Instructions an interpreter loop runs before handing the execution lock to a waiting thread. Each hand-over costs a
 * wake-up and a few microseconds: with two busy threads, 256 made the pair 5.8 times slower than one thread and 4096
 * 2.3 times (Release, x86-64), with hand-over latency still well under a millisecond. */
#define IRON_EXECUTION_QUANTUM 4096u

/* Native stack kept free below the deepest managed call, for the native work a call does before the next check. */
#define IRON_NATIVE_STACK_RESERVE (256u * 1024u)

/* The least native stack a thread started with a maximum stack size gets: the runtime's own native work (internal
 * calls, collections) needs more than the platform minimum. */
#define IRON_EXEC_MIN_THREAD_STACK ((iron_size)256u * 1024u)

/* Evaluation stack */
typedef struct iron_eval_stack {
    iron_stack_value_t *data;
    iron_u32 size;
    iron_u32 capacity;
} iron_eval_stack_t;

/* Stack operations */
/* Ends the process after printing message on stderr, for conditions .NET does not let managed code recover from
 * (stack overflow, a corrupt evaluation stack). */
IRON_API _Noreturn void iron_fail_fast(const char *message);

/* Ends the process for an exception that escaped a thread, as .NET does: "Unhandled exception. " and the exception's
 * ToString() on stderr, then an abort. */
IRON_API _Noreturn void iron_exec_fail_unhandled(iron_thread_context_t *thread, iron_exception_t *exception);

IRON_API void iron_stack_init(iron_eval_stack_t *stack, iron_allocator_t *alloc,
                               iron_u32 capacity);
IRON_API void iron_stack_destroy(iron_eval_stack_t *stack, iron_allocator_t *alloc);
IRON_API void iron_stack_push(iron_eval_stack_t *stack, iron_stack_value_t value);
IRON_API iron_stack_value_t iron_stack_pop(iron_eval_stack_t *stack);
IRON_API iron_stack_value_t *iron_stack_peek(iron_eval_stack_t *stack, iron_u32 depth);
IRON_API void iron_stack_dup(iron_eval_stack_t *stack);

/* Push helpers */
IRON_API void iron_stack_push_i32(iron_eval_stack_t *stack, iron_i32 value);
IRON_API void iron_stack_push_i64(iron_eval_stack_t *stack, iron_i64 value);
IRON_API void iron_stack_push_f32(iron_eval_stack_t *stack, iron_f32 value);
IRON_API void iron_stack_push_f64(iron_eval_stack_t *stack, iron_f64 value);
IRON_API void iron_stack_push_ptr(iron_eval_stack_t *stack, void *value);
IRON_API void iron_stack_push_obj(iron_eval_stack_t *stack, void *obj);
IRON_API void iron_stack_push_null(iron_eval_stack_t *stack);
IRON_API iron_bool iron_stack_value_init_default(iron_exec_context_t *ctx, iron_stack_value_t *value, iron_runtime_type_t *type);

/* Pop helpers */
IRON_API iron_i32 iron_stack_pop_i32(iron_eval_stack_t *stack);
IRON_API iron_i64 iron_stack_pop_i64(iron_eval_stack_t *stack);
IRON_API iron_f32 iron_stack_pop_f32(iron_eval_stack_t *stack);
IRON_API iron_f64 iron_stack_pop_f64(iron_eval_stack_t *stack);
IRON_API void *iron_stack_pop_ptr(iron_eval_stack_t *stack);
IRON_API void *iron_stack_pop_obj(iron_eval_stack_t *stack);

/* ============================================================================
 * Stack Frame
 * ============================================================================ */

/* Frame flags */
typedef enum iron_frame_flags {
    IRON_FRAME_NONE          = 0x00,
    IRON_FRAME_EXCEPTION     = 0x01,  /* Exception handler active */
    IRON_FRAME_FINALLY       = 0x02,  /* Finally block active */
    IRON_FRAME_FILTER        = 0x04,  /* Filter block active */
    IRON_FRAME_TAIL_CALL     = 0x08,  /* Tail call optimization */
    IRON_FRAME_CONSTRAINED   = 0x10,  /* Constrained call prefix */
    IRON_FRAME_FILTER_REJECTED = 0x20, /* Resume handler search after a false filter */
    IRON_FRAME_NARROW_ADDRESSED = 0x40 /* a managed pointer to a local or argument narrower than int32 was taken */
} iron_frame_flags_t;

/* A finally can itself contain protected regions, so continuations must nest. */
typedef struct iron_finally_continuation {
    struct iron_finally_continuation *previous;
    iron_exception_t *exception;
    iron_u32 handler_index;
    iron_u32 leave_offset;
    iron_u32 leave_target;
} iron_finally_continuation_t;

/* A catch handler that is executing; rethrow raises its exception again. Catch handlers of one frame nest lexically,
 * so the innermost one is the head of the list. */
typedef struct iron_active_catch {
    struct iron_active_catch *previous;
    iron_exception_t *exception;
    iron_u32 handler_offset;
    iron_u32 handler_length;
} iron_active_catch_t;

/* Stack frame */
struct iron_stack_frame {
    /* Method being executed */
    iron_runtime_method_t *method;
    
    /* Code pointer */
    const iron_u8 *code;
    iron_u32 code_size;
    iron_u32 ip;  /* Instruction pointer (offset) */
    iron_u32 instruction_ip;  /* offset of the instruction executing or last executed: exception dispatch searches from it */
    
    /* Arguments and locals */
    iron_stack_value_t *args;
    iron_u32 arg_count;
    iron_stack_value_t *locals;
    iron_u32 local_count;
    
    /* Evaluation stack base for this frame */
    iron_u32 stack_base;
    
    /* Exception handling */
    iron_u32 exception_handler_index;
    iron_u32 exception_search_offset;
    iron_u32 exception_filter_try_length;
    iron_exception_t *filter_exception;
    iron_finally_continuation_t *finally_continuation;
    iron_active_catch_t *active_catch;
    
    /* Flags and prefixes */
    iron_u32 flags;
    iron_runtime_type_t *constrained_type;  /* For constrained. prefix */
    iron_u8 unaligned_prefix;               /* For unaligned. prefix */
    iron_bool volatile_prefix;              /* For volatile. prefix */
    iron_bool tail_prefix;                  /* For tail. prefix */
    iron_bool readonly_prefix;              /* For readonly. prefix */
    iron_bool prefix_pending;               /* a prefix ran: its state is cleared after the next instruction */

    /* Native memory allocated by localloc is valid until this frame returns. */
    iron_arena_mark_t arena_mark;

    uintptr_t native_stack;                 /* the native stack address at the frame's entry */
    
    /* Previous frame (call stack) */
    iron_stack_frame_t *prev;
    
    /* Return value storage */
    iron_stack_value_t *return_value;
};

/* ============================================================================
 * Exception Handling
 * ============================================================================ */

/* iron_exception_t is a managed System.Exception object; its fields are reached through its type's field table. */

/* Exception state */
typedef struct iron_exception_state {
    iron_exception_t *current_exception;
    iron_stack_frame_t *throw_frame;
    iron_u32 throw_ip;
    iron_bool is_rethrow;
} iron_exception_state_t;

/* ============================================================================
 * Thread Context
 * ============================================================================ */

/* Thread state */
typedef enum iron_thread_state {
    IRON_THREAD_CREATED,
    IRON_THREAD_RUNNING,
    IRON_THREAD_SUSPENDED,
    IRON_THREAD_WAITING,
    IRON_THREAD_STOPPED
} iron_thread_state_t;

/* Thread context */
struct iron_thread_context {
    iron_exec_context_t *exec_ctx;
    iron_allocator_t *allocator;
    
    /* Thread identity */
    iron_u32 thread_id;
    const char *name;
    iron_thread_state_t state;
    
    /* Call stack */
    iron_stack_frame_t *current_frame;
    iron_u32 frame_count;
    uintptr_t native_stack_limit; /* calls below this address overflow; 0 until computed, 1 when unknown */
    iron_size native_stack_span;  /* the native stack above native_stack_limit at the thread's first managed call */
    iron_size native_call_bytes;  /* the native stack a managed call made by an old-interpreter frame takes, averaged */
    struct iron_stack_frame *ir_entry_frame; /* current_frame when the innermost IronIR activation started */
    iron_size max_stack_size;     /* Thread(start, maxStackSize): the native stack and frame stack bound; 0: defaults */
    
    /* Evaluation stack */
    iron_eval_stack_t eval_stack;
    
    /* Exception state */
    iron_exception_state_t exception_state;
    
    /* Thread-local storage */
    iron_hashmap_t tls;
    
    /* Synchronization */
    void *native_thread;     /* Platform-specific thread handle; written and read under the context's thread_lock */
    void *wait_handle;       /* What we're waiting on */
    
    /* Managed thread object */
    void *managed_thread;    /* System.Threading.Thread */

    /* Managed entry point and lifecycle state */
    iron_runtime_method_t *start_method;
    void *start_delegate;
    void *start_parameter;
    iron_result_t execution_result;
    iron_bool start_has_parameter;
    iron_bool native_joined;          /* joined or detached; written and read under the context's thread_lock */
    struct iron_thread_context *next_stopped;  /* the next of ctx->stopped_threads, under thread_lock */
    iron_bool owns_execution_lock;
    volatile iron_i32 background;    /* Thread.IsBackground (atomic, seq_cst): the process does not wait for it at exit */
    iron_bool runtime_thread;        /* a thread of the runtime (the finalizer thread), set before it is visible */
    void (*runtime_run)(struct iron_thread_context *thread, void *argument);   /* what a runtime thread runs */
    void *runtime_argument;
    iron_runtime_type_t *waiting_for_type_init;  /* a type another thread is initializing, while this one waits */
    
    /* Arena for frame allocations */
    iron_arena_t frame_arena;

    /* The IronIR frame stack (src/runtime/ir/ir_run.c); NULL until the thread first runs translated code. */
    struct iron_ir_thread *ir;

    /* The thread's blocks of [ThreadStatic] fields, owned by the type loader (runtime.h); NULL until first used. */
    struct iron_thread_statics *thread_statics;
};

/* Thread API */
IRON_API iron_result_t iron_thread_create(iron_thread_context_t **out_thread,
                                           iron_exec_context_t *ctx,
                                           iron_runtime_method_t *start_method,
                                           void *parameter);
IRON_API iron_result_t iron_thread_create_delegate(iron_thread_context_t **out_thread,
                                                    iron_exec_context_t *ctx,
                                                    void *managed_thread,
                                                    void *start_delegate,
                                                    void *parameter,
                                                    iron_bool has_parameter);
IRON_API void iron_thread_destroy(iron_thread_context_t *thread);

/* Thread(start, maxStackSize) for a thread not started yet: bytes of native stack the thread is started with (raised to
 * IRON_EXEC_MIN_THREAD_STACK, then by the platform to its page size and minimum), which also bound its IronIR frame
 * stack below the context's stack_limit. 0 restores the defaults. IRON_ERR_INVALID_STATE once the thread started. */
IRON_API iron_result_t iron_thread_set_max_stack_size(iron_thread_context_t *thread, iron_size bytes);

/* Thread.IsBackground of the thread started for managed_thread. IRON_ERR_NOT_FOUND when that thread has not been
 * started: the corlib keeps the flag in the managed Thread until Start, and sets it once the native thread exists. */
IRON_API iron_result_t iron_exec_thread_set_background(iron_exec_context_t *ctx, void *managed_thread, iron_bool background);
IRON_API iron_result_t iron_exec_thread_get_background(iron_exec_context_t *ctx, void *managed_thread, iron_bool *background);

/* Waits until every started foreground thread other than the main thread has ended, as .NET does once Main returns
 * (the calling thread gives up the execution lock while it waits). IRON_TRUE when background threads are still
 * running then: the host ends the process with iron_exec_abandon instead of destroying the context. */
IRON_API iron_bool iron_exec_wait_foreground_threads(iron_exec_context_t *ctx);

/* Stops managed execution for good while background threads still run, at process exit: takes the execution lock and
 * never releases it, so no managed code runs again. The context and its domain must not be destroyed afterwards. */
IRON_API void iron_exec_abandon(iron_exec_context_t *ctx);
IRON_API iron_result_t iron_thread_ctx_start(iron_thread_context_t *thread);

/* Starts a runtime thread (the finalizer thread): a background context in ctx->threads, flagged runtime_thread, so
 * iron_exec_wait_foreground_threads neither waits for it nor counts it as a background thread still running. The
 * native thread calls run(thread, argument), which enters and leaves execution itself; when run returns, the thread
 * releases its stacks and ends as a managed thread does. Its owner stops it before iron_exec_destroy joins it. */
typedef void (*iron_runtime_thread_fn)(iron_thread_context_t *thread, void *argument);
IRON_API iron_result_t iron_exec_start_runtime_thread(iron_exec_context_t *ctx, iron_runtime_thread_fn run, void *argument,
                                                      iron_thread_context_t **out_thread);
IRON_API iron_result_t iron_thread_ctx_join(iron_thread_context_t *thread,
                                             iron_u32 timeout_ms);

/* ============================================================================
 * Execution Context
 * ============================================================================ */

/* Which interpreter runs IL methods while both exist (docs/design/ironir.md, section 14). IRON_EXEC_ENGINE_IR runs
 * each method on IronIR when the translator supports it and on the old interpreter otherwise. */
typedef enum iron_exec_engine {
    IRON_EXEC_ENGINE_IR,
    IRON_EXEC_ENGINE_OLD
} iron_exec_engine_t;

/* The default IronIR frame stack of a thread: 64 MB of slots and frame records on 64-bit targets, 16 MB on 32-bit
 * ones (docs/design/ironir.md, section 4.3). */
#define IRON_EXEC_DEFAULT_STACK_LIMIT ((iron_size)(sizeof(void *) == 8 ? 64u : 16u) * 1024u * 1024u)

/* Execution context - global interpreter state */
struct iron_exec_context {
    iron_allocator_t *allocator;
    
    /* Domain */
    iron_domain_t *domain;
    iron_assembly_t *entry_assembly;
    
    /* Threads */
    iron_thread_context_t *main_thread;
    iron_thread_context_t **threads;
    iron_u32 thread_count;
    iron_u32 thread_capacity;
    iron_u32 next_thread_id;
    iron_thread_context_t *stopped_threads;  /* stopped threads not reaped yet, linked by next_stopped, under thread_lock */

    /* Platform synchronization state, kept opaque outside the execution engine. */
    void *thread_tls;
    void *thread_lock;
    void *execution_lock;
    volatile iron_i32 execution_waiters;    /* threads blocked on execution_lock (atomic, seq_cst) */
    volatile iron_i32 execution_turns;      /* times execution_lock was acquired (atomic, seq_cst) */
    
    /* Current thread (use iron_exec_get_current_thread) */
    iron_thread_context_t *current_thread;
    
    /* Internal call table */
    iron_hashmap_t internal_calls;

    /* The engine that runs methods, and the bytes of IronIR frame stack a thread may use (iron_exec_config_t). */
    iron_exec_engine_t engine;
    iron_size ir_stack_limit;

    /* Interned strings (ldstr literals, String.Intern): string object -> the GC handle that keeps it alive, keyed by
     * content. Accessed under the execution lock. */
    iron_hashmap_t interned_strings;
    void *resolved_internal_methods;
    
    /* GC - uses iron_gc_t from gc.h */
    iron_gc_t gc;
    
    /* Synchronization primitives pool */
    void *sync_pool;
    
    /* Debug/profiling hooks */
    void (*on_method_enter)(iron_exec_context_t *ctx, iron_runtime_method_t *method);
    void (*on_method_exit)(iron_exec_context_t *ctx, iron_runtime_method_t *method);
    void (*on_exception)(iron_exec_context_t *ctx, iron_exception_t *ex);
    void (*on_breakpoint)(iron_exec_context_t *ctx, iron_u32 ip);
    void *debug_user_data;
};

/* Settings of an execution context; IRON_EXEC_DEFAULT_CONFIG holds the defaults. */
typedef struct iron_exec_config {
    iron_gc_config_t gc;
    iron_exec_engine_t engine;
    iron_size stack_limit;         /* bytes of IronIR frame stack per thread; past it the process ends ("Stack overflow.") */
} iron_exec_config_t;

#define IRON_EXEC_DEFAULT_CONFIG { IRON_GC_DEFAULT_CONFIG, IRON_EXEC_ENGINE_IR, IRON_EXEC_DEFAULT_STACK_LIMIT }

/* Execution context API; a NULL config selects IRON_EXEC_DEFAULT_CONFIG. */
IRON_API iron_result_t iron_exec_create(iron_exec_context_t **out_ctx,
                                         iron_domain_t *domain,
                                         const iron_exec_config_t *config);
IRON_API void iron_exec_destroy(iron_exec_context_t *ctx);
IRON_API iron_thread_context_t *iron_exec_get_current_thread(iron_exec_context_t *ctx);

/* RuntimeHelpers.TryEnsureSufficientExecutionStack for thread: at least 128 KiB (64 KiB on 32-bit hosts, CoreCLR's
 * margin) left in IronIR's frame stack, and above the point where a managed call overflows the native stack a margin
 * of at least that size scaled by the native stack the thread's old-interpreter calls take (design/ironir.md 4.3). */
IRON_API iron_bool iron_exec_sufficient_execution_stack(iron_thread_context_t *thread);
IRON_API iron_thread_context_t *iron_exec_find_managed_thread(iron_exec_context_t *ctx, void *managed_thread);
IRON_API iron_bool iron_exec_enter_execution(iron_exec_context_t *ctx);
IRON_API void iron_exec_leave_execution(iron_exec_context_t *ctx, iron_bool acquired);
/* The same for a thread the caller already holds, without the thread-local lookup (the interpreter loop). */
IRON_API iron_bool iron_exec_enter_execution_as(iron_thread_context_t *thread);
IRON_API void iron_exec_leave_execution_as(iron_thread_context_t *thread, iron_bool acquired);
/* Hands the execution lock to a waiting thread, if any, and takes it back after that thread has had its turn. */
IRON_API void iron_exec_yield_execution(iron_thread_context_t *thread);
IRON_API iron_bool iron_exec_suspend_execution(iron_exec_context_t *ctx);
IRON_API void iron_exec_resume_execution(iron_exec_context_t *ctx, iron_bool suspended);

/* ============================================================================
 * IL Interpreter
 * ============================================================================ */

/* Interpreter result */
typedef enum iron_interp_result {
    IRON_INTERP_OK,
    IRON_INTERP_RETURN,
    IRON_INTERP_EXCEPTION,
    IRON_INTERP_BREAK,
    IRON_INTERP_ERROR
} iron_interp_result_t;

/* What the IronIR front end found in a method body (src/runtime/ir/ir_check.c; docs/design/ironir.md, section 3). */
typedef enum iron_ir_check_status {
    IRON_IR_CHECK_OK,
    IRON_IR_CHECK_INVALID,      /* invalid IL: the translator raises InvalidProgramException */
    IRON_IR_CHECK_UNRESOLVED,   /* a token does not resolve: the translator raises its resolution exception */
    IRON_IR_CHECK_NO_MEMORY
} iron_ir_check_status_t;

typedef struct iron_ir_check_result {
    iron_ir_check_status_t status;
    iron_u32 il_offset;         /* the instruction (or clause) the finding is about */
    iron_token_t token;         /* the token that did not resolve, for IRON_IR_CHECK_UNRESOLVED */
    const char *reason;         /* a static description, NULL when OK */
} iron_ir_check_result_t;

/* Decodes, validates and type-checks the IL body of method as the IronIR translator will, resolving its tokens in
 * the method's generic context; runs under the execution lock of the calling thread. Generates no code. */
IRON_API iron_ir_check_result_t iron_ir_check_method(iron_thread_context_t *thread, iron_runtime_method_t *method);

/* Translates method to IronIR as its first call would, then frees the code (a test of the translator); IRON_FALSE, with
 * reason set to a static text, when IronIR does not run the method yet. Runs under the execution lock. */
IRON_API iron_bool iron_ir_try_translate(iron_thread_context_t *thread, iron_runtime_method_t *method, const char **reason);

/* The method of the managed frame depth levels below the innermost one of thread (0: the innermost, the caller of the
 * internal call that asks), across the frames of both engines; NULL past the outermost frame. Runs on thread itself,
 * under the execution lock. */
IRON_API iron_runtime_method_t *iron_exec_frame_method(iron_thread_context_t *thread, iron_u32 depth);

/* Execute a method */
IRON_API iron_result_t iron_exec_method(iron_exec_context_t *ctx,
                                         iron_runtime_method_t *method,
                                         iron_stack_value_t *args,
                                         iron_u32 arg_count,
                                         iron_stack_value_t *result);
IRON_API iron_result_t iron_exec_invoke_delegate(iron_thread_context_t *thread,
                                                  void *delegate_object,
                                                  void *parameter,
                                                  iron_bool has_parameter,
                                                  iron_stack_value_t *result);

/* Executes up to budget instructions of the current frame; stops early at a call return, an exception, a finally entry
 * or when the thread no longer holds the execution lock. IRON_INTERP_OK means the frame continues. */
IRON_API iron_interp_result_t iron_exec_instructions(iron_thread_context_t *thread, iron_u32 budget);

static inline iron_interp_result_t iron_exec_instruction(iron_thread_context_t *thread)
{
    return iron_exec_instructions(thread, 1);
}

/* Enter a finally/fault or discard continuations exited by exception dispatch. */
IRON_API iron_bool iron_exec_enter_finally(iron_thread_context_t *thread, iron_u32 handler_index,
                                           iron_u32 leave_offset, iron_u32 leave_target, iron_exception_t *exception);
IRON_API void iron_exec_discard_finally(iron_thread_context_t *thread, iron_u32 target_offset);

/* Records that the current frame enters the catch handler of clause for exception, after ending the catch handlers
 * whose range does not contain that handler; IRON_FALSE when the record cannot be allocated. */
IRON_API iron_bool iron_exec_enter_catch(iron_thread_context_t *thread, const iron_exception_clause_t *clause, iron_exception_t *exception);

/* Ends the current frame's catch handlers whose range does not contain offset (all of them for UINT32_MAX). */
IRON_API void iron_exec_end_catches(iron_thread_context_t *thread, iron_u32 offset);

/* Execute until return or exception */
IRON_API iron_result_t iron_exec_run(iron_thread_context_t *thread);

/* Execute assembly entry point (Main method) */
IRON_API iron_result_t iron_exec_entry_point(iron_exec_context_t *ctx,
                                              iron_runtime_method_t *entry_point,
                                              const char **args,
                                              int argc,
                                              int *exit_code);

/* Resolve and validate managed references, including runtime Type descriptors. */
IRON_API iron_runtime_type_t *iron_managed_reference_get_type(iron_domain_t *domain,
                                                               void *object);
IRON_API iron_bool iron_managed_reference_is_assignable(iron_domain_t *domain,
                                                         void *object,
                                                         iron_runtime_type_t *target_type);

/* Convert between typed storage, evaluation-stack values, and boxed objects. */
IRON_API iron_bool iron_stack_value_load_from_storage(iron_exec_context_t *ctx,
                                                       iron_stack_value_t *result,
                                                       const void *storage,
                                                       iron_runtime_type_t *type);
IRON_API iron_bool iron_stack_value_store_to_storage(void *owner,
                                                      void *storage,
                                                      iron_runtime_type_t *type,
                                                      const iron_stack_value_t *value);
IRON_API iron_bool iron_stack_value_box(iron_exec_context_t *ctx, iron_runtime_type_t *type,
                                        const iron_stack_value_t *value, void **result);
IRON_API iron_bool iron_box_storage_value(iron_exec_context_t *ctx, iron_runtime_type_t *type, const void *storage, void **result);
IRON_API iron_result_t iron_nullable_unbox(iron_exec_context_t *ctx, iron_runtime_type_t *type, void *object, iron_stack_value_t *result);

/* Creates a delegate of delegate_type bound to method and target, as Delegate.CreateDelegate does (II.14.6): an open
 * static method (target NULL), an instance method closed over target (target may be NULL), an open instance method
 * whose this is Invoke's first argument (target NULL), or, when allow_closed_static, a static method closed over its
 * first argument (target, which may be NULL for a reference-type parameter). Parameters may be contravariant and the
 * return covariant for reference types; a closed virtual method is resolved on target. IRON_ERR_INVALID_SIGNATURE
 * when the method does not bind to the delegate type (Delegate.CreateDelegate throws ArgumentException or returns
 * null), IRON_ERR_INVALID_ARGUMENT when delegate_type is not a delegate type. */
IRON_API iron_result_t iron_delegate_bind(iron_exec_context_t *ctx, iron_runtime_type_t *delegate_type, void *target, iron_runtime_method_t *method,
                                          iron_bool allow_closed_static, void **result);

/* Calls method as a call instruction does: its arg_count arguments ("this" first) are on top of thread's evaluation
 * stack; they are popped and the result, if any, is pushed. IRON_ERR_EXCEPTION when the call threw. */
IRON_API iron_result_t iron_exec_call(iron_thread_context_t *thread,
                                       iron_runtime_method_t *method,
                                       iron_u32 arg_count);

/* Virtual call dispatch */
IRON_API iron_runtime_method_t *iron_exec_resolve_virtual(iron_runtime_type_t *obj_type,
                                                           iron_runtime_method_t *method);

/* ============================================================================
 * Object Allocation
 * ============================================================================ */

/* Allocate new object */
IRON_API void *iron_gc_alloc(iron_exec_context_t *ctx, 
                              iron_runtime_type_t *type);

/* Allocate array */
IRON_API void *iron_gc_alloc_array(iron_exec_context_t *ctx,
                                    iron_runtime_type_t *element_type,
                                    iron_u32 length);

IRON_API void *iron_gc_alloc_mdarray(iron_exec_context_t *ctx,
                                      iron_runtime_type_t *array_type,
                                      const iron_u32 *lengths,
                                      const iron_i32 *lower_bounds,
                                      iron_u32 rank);

/* The interned string with the characters of string: string itself when none was interned yet (it is then interned
 * and kept alive for the life of the context), or string when interning cannot allocate. */
IRON_API void *iron_exec_intern_string(iron_exec_context_t *ctx, void *string);
/* The interned string with the characters of string, or NULL (String.IsInterned). */
IRON_API void *iron_exec_find_interned_string(iron_exec_context_t *ctx, void *string);

/* Allocate string */
IRON_API void *iron_gc_alloc_string(iron_exec_context_t *ctx,
                                     const iron_u16 *chars,
                                     iron_u32 length);
IRON_API void *iron_gc_alloc_string_utf8(iron_exec_context_t *ctx,
                                          const char *utf8);

/* Box value type */
IRON_API void *iron_gc_box(iron_exec_context_t *ctx,
                            iron_runtime_type_t *type,
                            const void *value);

/* Unbox value type */
IRON_API void *iron_gc_unbox(void *obj, iron_runtime_type_t *type);

/* ============================================================================
 * Exception Handling
 * ============================================================================ */

/* Throw exception */
IRON_API void iron_throw(iron_thread_context_t *thread, iron_exception_t *ex);
/* Throws InvalidCastException with .NET's message for a cast of an object of type source to type target ("Unable to
 * cast object of type 'X' to type 'Y'."); without both types, the generic message. */
IRON_API void iron_throw_cast_failure(iron_thread_context_t *thread, const iron_runtime_type_t *source, const iron_runtime_type_t *target);
/* Wraps the exception the type initializer of type raised (the thread's current exception) in a new
 * System.TypeInitializationException(type's full name, inner); NULL when it cannot be created. */
IRON_API iron_exception_t *iron_exec_wrap_type_initializer_failure(iron_thread_context_t *thread, iron_runtime_type_t *type);

/* Throws a new exception of the named corlib type with message; IRON_FALSE when it cannot be created. */
IRON_API iron_bool iron_throw_new(iron_thread_context_t *thread, const char *type_name, const char *message);
/* The same for an exception type already resolved (a well-known corlib type); IRON_FALSE when it cannot be created. */
IRON_API iron_bool iron_throw_new_type(iron_thread_context_t *thread, iron_runtime_type_t *type, const char *message);

/* Throws OutOfMemoryException and clears the GC's allocation failure; IRON_INTERP_ERROR when it cannot be created. */
IRON_API iron_interp_result_t iron_throw_out_of_memory(iron_thread_context_t *thread);

/* Throw common exceptions */
IRON_API void iron_throw_null_reference(iron_thread_context_t *thread);
IRON_API void iron_throw_index_out_of_range(iron_thread_context_t *thread);
IRON_API void iron_throw_invalid_cast(iron_thread_context_t *thread);
IRON_API void iron_throw_overflow(iron_thread_context_t *thread);
IRON_API void iron_throw_arithmetic(iron_thread_context_t *thread);
IRON_API void iron_throw_divide_by_zero(iron_thread_context_t *thread);

/* Find exception handler */
IRON_API iron_bool iron_find_exception_handler(iron_thread_context_t *thread,
                                                iron_exception_t *ex,
                                                iron_stack_frame_t **out_frame,
                                                iron_u32 *out_handler_index);

/* ============================================================================
 * Internal Call Registration
 * ============================================================================ */

/* Internal call entry */
typedef struct iron_internal_call {
    const char *type_name;
    const char *method_name;
    const char *signature;
    iron_internal_call_fn fn;
} iron_internal_call_t;

/* Register internal call */
IRON_API iron_result_t iron_register_internal_call(iron_exec_context_t *ctx,
                                                    const char *type_name,
                                                    const char *method_name,
                                                    const char *signature,
                                                    iron_internal_call_fn fn);

/* Register multiple internal calls */
IRON_API iron_result_t iron_register_internal_calls(iron_exec_context_t *ctx,
                                                     const iron_internal_call_t *calls,
                                                     iron_u32 count);

/* Lookup internal call */
/* Writes the registration key of an InternalCall method, "Namespace.Type::Method(ParamType,...)"; IRON_FALSE when its
 * signature cannot be decoded or the key does not fit. */
IRON_API iron_bool iron_internal_call_key(iron_runtime_method_t *method, char *key, iron_size key_size);

/* Bytes enough for any key iron_internal_call_key writes for the corlib. */
#define IRON_INTERNAL_CALL_KEY_SIZE 1024

IRON_API iron_internal_call_fn iron_lookup_internal_call(iron_exec_context_t *ctx,
                                                          iron_runtime_method_t *method);

/* ============================================================================
 * Synchronization Primitives
 * ============================================================================ */

/* Monitor (object lock) */
IRON_API iron_result_t iron_monitor_enter(iron_exec_context_t *ctx, void *obj);
IRON_API iron_result_t iron_monitor_exit(iron_exec_context_t *ctx, void *obj);
/* Whether the current thread holds obj's monitor; an object that was never locked has no monitor and none is created. */
IRON_API iron_result_t iron_monitor_is_entered(iron_exec_context_t *ctx, void *obj, iron_bool *entered);
IRON_API iron_result_t iron_monitor_try_enter(iron_exec_context_t *ctx, void *obj,
                                               iron_u32 timeout_ms, iron_bool *acquired);
IRON_API iron_result_t iron_monitor_wait(iron_exec_context_t *ctx, void *obj,
                                          iron_u32 timeout_ms, iron_bool *signaled);
IRON_API iron_result_t iron_monitor_pulse(iron_exec_context_t *ctx, void *obj);
IRON_API iron_result_t iron_monitor_pulse_all(iron_exec_context_t *ctx, void *obj);
IRON_API void iron_monitor_destroy_object(iron_exec_context_t *ctx, void *obj);
/* Destroys the monitors of the type descriptors locked as System.Type objects (lock (typeof(T))), when the context
 * that created them goes away. */
IRON_API void iron_monitor_destroy_types(iron_exec_context_t *ctx);

#endif /* IRON_EXEC_H */
