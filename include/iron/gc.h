/*
 * IronNet CLR Interpreter
 * gc.h - Garbage Collector interface
 * 
 * Mark-and-sweep collector with strong, pinned and weak (short and long) handles and finalization
 * 
 * C11, with compiler-specific code behind portability wrappers
 */

#ifndef IRON_GC_H
#define IRON_GC_H

#include "platform.h"
#include "types.h"
#include "forward.h"
#include "memory.h"

/* Header in front of every managed object (docs/design/gc.md section 3.1): two words, 8 bytes on 32-bit targets and 16
 * on 64-bit ones, so payloads stay 8-aligned. IRON_GC_HEADER and IRON_GC_OBJECT convert between the two. Only src/gc
 * reads it; other code uses the accessors below (iron_gc_get_type, iron_gc_get_size, iron_gc_get_sync_block).
 * - type: the exact type; NULL only in a free cell of the heap, whose sync word then links the next free cell.
 * - sync: IRON_GC_SYNC_NO_FINALIZE (GC.SuppressFinalize) in bit 0, and the object's monitor (monitor.c), or 0 before
 *   the object is first locked, in the other bits. monitor.c allocates monitors aligned so that their address leaves
 *   the flag bits clear, and iron_gc_set_sync_block refuses one that does not. Read and written under the execution
 *   lock. */
typedef struct iron_gc_header {
    iron_runtime_type_t *type;
    uintptr_t sync;
} iron_gc_header_t;

#define IRON_GC_SYNC_NO_FINALIZE ((uintptr_t)1)
#define IRON_GC_SYNC_FLAGS IRON_GC_SYNC_NO_FINALIZE

#define IRON_GC_HEADER(obj) (((iron_gc_header_t *)(obj)) - 1)
#define IRON_GC_OBJECT(header) ((void *)((header) + 1))

/* The type of a managed object, or NULL for NULL. Inline: the interpreters read it on hot paths. */
static inline iron_runtime_type_t *iron_gc_get_type(const void *obj)
{
    return obj ? IRON_GC_HEADER(obj)->type : NULL;
}

/* The payload size of a managed object in bytes (the header excluded), or 0 for NULL: from the length for an array or
 * a string, the type's instance size for anything else (gc.c). */
IRON_API iron_size iron_gc_get_size(const void *obj);

/* The monitor of obj (monitor.c), NULL before it is first locked; also written under the context's thread_lock. */
static inline void *iron_gc_get_sync_block(const void *obj)
{
    return (void *)(IRON_GC_HEADER(obj)->sync & ~IRON_GC_SYNC_FLAGS);
}

/* Stores monitor (or NULL) as the monitor of obj, keeping the flags. IRON_FALSE, storing nothing, when the address of
 * monitor has a flag bit set: monitors are allocated aligned to at least IRON_GC_SYNC_FLAGS + 1 bytes, and an
 * allocator that ignores the alignment it is asked for gets the monitor refused rather than the flags corrupted. */
static inline iron_bool iron_gc_set_sync_block(void *obj, void *monitor)
{
    iron_gc_header_t *header = IRON_GC_HEADER(obj);

    if (((uintptr_t)monitor & IRON_GC_SYNC_FLAGS) != 0) {
        return IRON_FALSE;
    }
    header->sync = (uintptr_t)monitor | (header->sync & IRON_GC_SYNC_FLAGS);
    return IRON_TRUE;
}

/* ============================================================================
 * GC Configuration
 * ============================================================================ */

typedef struct iron_gc_config {
    iron_size initial_heap_size;
    iron_size max_heap_size;
    iron_size threshold;           /* Bytes allocated before collection */
    iron_bool enable_finalization;
    iron_u32 retained_chunks;      /* empty 1 MiB chunks a collection keeps committed for reuse; the others decommit */
} iron_gc_config_t;

#define IRON_GC_DEFAULT_CONFIG { \
    1024 * 1024,      /* 1MB initial */ \
    256 * 1024 * 1024, /* 256MB max */ \
    512 * 1024,       /* 512KB threshold */ \
    IRON_TRUE,        /* Enable finalization */ \
    4                 /* retained chunks */ \
}

/* ============================================================================
 * GC Statistics
 * ============================================================================ */

typedef struct iron_gc_stats {
    iron_size total_allocated;
    iron_size total_freed;
    iron_size current_heap_size;
    iron_size peak_heap_size;
    iron_size committed_heap_size;      /* memory the heap holds committed for objects: chunks and large objects */
    iron_u32 collection_count;
    iron_u32 object_count;
    iron_u32 finalized_count;
} iron_gc_stats_t;

/* ============================================================================
 * GC Handle Types
 * ============================================================================ */

/* The kinds of GC handles (docs/design/gc.md, section 6.4). */
typedef enum iron_gc_handle_type {
    IRON_GC_HANDLE_NORMAL,     /* strong: keeps the target alive */
    IRON_GC_HANDLE_PINNED,     /* strong; the target does not move (no object moves in this collector) */
    IRON_GC_HANDLE_WEAK,       /* weak short: cleared when the target is found dead, before finalization */
    IRON_GC_HANDLE_WEAK_TRACK, /* weak long: cleared only when the target is still dead after finalization */
    IRON_GC_HANDLE_TYPE_COUNT
} iron_gc_handle_type_t;

/* A GC handle: a slot of the context's handle table (src/gc/handles.c), valid until iron_gc_handle_free. */
typedef struct iron_gc_handle iron_gc_handle_t;

/* ============================================================================
 * GC State
 * ============================================================================ */

/* A copy in progress: the object that contains source stays alive while the copy allocates. */
typedef struct iron_gc_copy_source {
    struct iron_gc_copy_source *previous;
    const void *source;
} iron_gc_copy_source_t;

/* An object marked but not scanned yet; an array is scanned in chunks, from element next_element on (gc.c). */
typedef struct iron_gc_mark_entry {
    void *object;
    iron_u32 next_element;
} iron_gc_mark_entry_t;

/* What a root enumerator reports to the collector (docs/design/gc.md section 6.1), called only during a collection,
 * under the execution lock, by the collecting thread; none of the callbacks allocates or runs managed code.
 * - reference: slot holds an object reference or NULL; the slot's address is passed so a moving collector can update
 *   it.
 * - interior: a managed pointer: the object containing address (or ending at it) is kept; an address outside the heap
 *   (a frame slot, static data, native memory) is ignored; resolved in O(1) through the chunk map.
 * - value: unboxed value-type storage (its first field byte) whose type holds references: marked through the type's
 *   descriptor (iron_gc_type_prepare it beforehand), else through its field metadata. */
typedef struct iron_gc_root_visitor {
    void (*reference)(void *context, void **slot);
    void (*interior)(void *context, void *address);
    void (*value)(void *context, void *storage, iron_runtime_type_t *type);
    void *context;
} iron_gc_root_visitor_t;

/* An embedder's own roots: scanner reports them through visitor in every collection, after the runtime's roots. */
typedef void (*iron_gc_root_scanner_fn)(const iron_gc_root_visitor_t *visitor, void *user_data);

typedef struct iron_gc {
    iron_allocator_t *allocator;
    iron_exec_context_t *exec_ctx;
    
    /* Configuration */
    iron_gc_config_t config;
    
    /* Objects: the heap of chunks and large objects (heap.c) */
    struct iron_gc_heap *heap;
    
    /* Handles: the handle table, created with the first handle (handles.c) */
    struct iron_gc_handle_table *handles;

    /* Finalization: the finalizable list, the ready queue and the finalizer thread (finalizer.c); NULL when
     * config.enable_finalization is off */
    struct iron_gc_finalization *finalization;
    
    /* Statistics */
    iron_gc_stats_t stats;
    
    /* State */
    iron_bool collection_in_progress;
    iron_gc_copy_source_t *copy_sources;    /* copies in progress, under the execution lock */
    iron_size next_collection_heap;         /* heap size that starts the next collection (adaptive trigger) */
    iron_bool allocation_failed;            /* an allocation ran out of memory; cleared by whoever reports it */

    /* Marking: objects marked and not scanned yet; overflowed when the stack could not grow (gc_drain rescans) */
    iron_gc_mark_entry_t *mark_stack;
    iron_size mark_stack_count;
    iron_size mark_stack_capacity;
    iron_bool mark_stack_overflowed;

    /* The vtable slot of Object.Finalize; finalize_slot_state is 0 until looked up, 1 found, 2 absent */
    iron_u32 finalize_slot;
    iron_u8 finalize_slot_state;
    
    /* Root scanning callback */
    iron_gc_root_scanner_fn scan_roots;
    void *scan_roots_data;
} iron_gc_t;

/* ============================================================================
 * GC API
 * ============================================================================ */

/* Initialize GC */
IRON_API iron_result_t iron_gc_init(iron_gc_t *gc, 
                                     iron_exec_context_t *ctx,
                                     const iron_gc_config_t *config);

/* Shutdown GC */
IRON_API void iron_gc_shutdown(iron_gc_t *gc);

/* A zeroed object of type (never NULL: a NULL type marks a free cell) with size bytes of payload, at least the
 * type's instance size unless type is an array; NULL when out of memory. */
IRON_API void *iron_gc_alloc_object(iron_gc_t *gc, iron_runtime_type_t *type, iron_size size);

/* Allocate an object of type and copy size bytes into it from source (zeroed when source is NULL). source may point
 * into storage whose owning object no longer has a root (a value popped from the evaluation stack): the object that
 * contains source is kept alive by any collection the allocation starts. */
IRON_API void *iron_gc_alloc_copy(iron_gc_t *gc, iron_runtime_type_t *type, iron_size size, const void *source);

/* Allocate array */
IRON_API void *iron_gc_alloc_array_raw(iron_gc_t *gc,
                                        iron_runtime_type_t *element_type,
                                        iron_size element_size,
                                        iron_u32 length);

IRON_API void *iron_gc_alloc_mdarray_raw(iron_gc_t *gc,
                                          iron_runtime_type_t *array_type,
                                          iron_runtime_type_t *element_type,
                                          iron_size element_size,
                                          const iron_u32 *lengths,
                                          const iron_i32 *lower_bounds,
                                          iron_u32 rank);

IRON_API iron_u32 iron_array_get_length(const void *array);
IRON_API iron_u32 iron_array_get_rank(const void *array);
IRON_API iron_bool iron_array_get_dimension_length(const void *array,
                                                    iron_u32 dimension,
                                                    iron_u32 *length);
IRON_API iron_bool iron_array_get_lower_bound(const void *array,
                                              iron_u32 dimension,
                                              iron_i32 *lower_bound);
IRON_API iron_bool iron_array_get_element_offset(const void *array,
                                                 const iron_i32 *indices,
                                                 iron_u32 rank,
                                                 iron_size *offset);
IRON_API iron_size iron_array_get_element_size(const void *array);
IRON_API iron_runtime_type_t *iron_array_get_element_type(const void *array);
IRON_API void *iron_array_get_data(void *array);
IRON_API const void *iron_array_get_const_data(const void *array);

/* Force collection */
IRON_API void iron_gc_collect(iron_gc_t *gc);

/* Collect if threshold reached */
IRON_API void iron_gc_collect_if_needed(iron_gc_t *gc);

/* Get statistics */
IRON_API void iron_gc_get_stats(iron_gc_t *gc, iron_gc_stats_t *stats);

/* ============================================================================
 * GC Handles
 * ============================================================================ */

/* Handles are allocated, read, written and freed under the execution lock; each operation is O(1) and none
 * allocates managed memory. */

/* A new handle of type holding target (NULL allowed); NULL when out of memory or type is not a handle type. */
IRON_API iron_gc_handle_t *iron_gc_handle_alloc(iron_gc_t *gc,
                                                 void *target,
                                                 iron_gc_handle_type_t type);

/* The same for a handle managed code holds (GCHandle, WeakReference): only such a handle resolves from its value
 * (iron_gc_handle_from_value), so a value from managed code never reaches the runtime's own handles. */
IRON_API iron_gc_handle_t *iron_gc_handle_alloc_managed(iron_gc_t *gc, void *target, iron_gc_handle_type_t type);

/* Frees handle; its slot is reused by a later allocation. */
IRON_API void iron_gc_handle_free(iron_gc_t *gc, iron_gc_handle_t *handle);

/* The target of handle: NULL once a weak handle's target was collected. */
IRON_API void *iron_gc_handle_get_target(const iron_gc_handle_t *handle);

IRON_API void iron_gc_handle_set_target(iron_gc_handle_t *handle, void *target);

/* The address of handle's target slot, stable until the handle is freed: a store of a reference through it is a store
 * to the handle (native code uses a strong handle's slot as rooted storage). */
IRON_API void **iron_gc_handle_target_slot(iron_gc_handle_t *handle);

IRON_API iron_gc_handle_type_t iron_gc_handle_get_type(const iron_gc_t *gc, const iron_gc_handle_t *handle);

/* The value that stands for handle in managed code (GCHandle.ToIntPtr, the handle a WeakReference keeps): never 0. */
IRON_API uintptr_t iron_gc_handle_to_value(const iron_gc_handle_t *handle);

/* The allocated managed handle (iron_gc_handle_alloc_managed) value stands for, or NULL when value is not one: 0, a
 * freed handle's value (also once its slot is reused, until the slot's generation counter wraps: 256 reuses on 32-bit
 * targets, 2^32 on 64-bit ones), a runtime handle's value, any other number. Values come from managed code, so every
 * value is checked, in O(1). */
IRON_API iron_gc_handle_t *iron_gc_handle_from_value(const iron_gc_t *gc, uintptr_t value);

/* ============================================================================
 * Object Operations
 * ============================================================================ */

/* The object whose payload holds address, its end included (an end pointer of an array), or NULL; O(1). The padding of
 * a cell or span after the payload also belongs to the object. */
IRON_API void *iron_gc_find_containing_object(const iron_gc_t *gc, const void *address);

/* Whether object is a live managed object of gc (not a type descriptor, a static or native memory): O(1). */
IRON_API iron_bool iron_gc_is_heap_object(const iron_gc_t *gc, const void *object);

/* owner when it is a live object whose payload holds address (its end included), else NULL; O(1). */
IRON_API void *iron_gc_object_containing(const iron_gc_t *gc, void *owner, const void *address);

/* GC.SuppressFinalize: obj's pending registrations are dropped when they come due (finalizer.c). */
IRON_API void iron_gc_suppress_finalize(void *obj);

/* GC.ReRegisterForFinalize: clears a suppression, or registers obj (an instance of a type with a finalizer) once more.
 * IRON_FALSE when the registration cannot be allocated. */
IRON_API iron_bool iron_gc_reregister_finalize(iron_gc_t *gc, void *obj);

/* GC.WaitForPendingFinalizers: gives up the execution lock until the finalizer thread has run every queued finalizer
 * and found the queue empty; returns at once on the finalizer thread, as .NET does. Called under the execution lock. */
IRON_API void iron_gc_wait_for_pending_finalizers(iron_gc_t *gc);

/* Stops the finalizer thread for good and joins it, as .NET does at exit: the finalizer running completes (one that
 * never returns blocks the caller, as it blocks the exit of a .NET process), finalizers still queued do not run.
 * Called without the execution lock: by the host on every exit path of iron_host_run, and by iron_exec_destroy (a
 * no-op once stopped). */
IRON_API void iron_gc_finalizer_stop(iron_gc_t *gc);

/* ============================================================================
 * Write Barriers (for future generational GC)
 * ============================================================================ */

/* Write barrier for reference field */
IRON_API void iron_gc_write_barrier(void *obj, void **field, void *value);

/* Write barrier for value type containing references */
IRON_API void iron_gc_write_barrier_value(void *obj, void *field_addr, 
                                           iron_runtime_type_t *field_type,
                                           const void *value);

/* ============================================================================
 * Root Scanning
 * ============================================================================ */

/* Builds the collector's descriptor of type (its reference slots) with the domain's allocator once its layout is final,
 * and those of the value types it contains; succeeds without building while the layout is provisional (the collector
 * then scans the type through its fields). Called outside collections: at allocation, when static storage is laid
 * out, and by the execution core for value types its frames hold. An error means out of memory. */
IRON_API iron_result_t iron_gc_type_prepare(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* Whether an instance of type (a value of it, for a value type) holds references: an instance field, those of
 * embedded value types included, holds an object reference; for an array type, whether its elements do. The rule of
 * CoreCLR's MethodTable::ContainsGCPointers, which Marshal.IsPinnable and pinned GC handles use. Read from the
 * descriptor when it is built, else from the field metadata; allocates nothing. */
IRON_API iron_bool iron_gc_type_contains_references(const iron_runtime_type_t *type);

/* Builds the collector's descriptor of the statics of type (the reference slots of its static data and of its blocks
 * of thread statics) once their layout is done, with the descriptors of their value types; succeeds without building
 * while one of those has a provisional layout (the statics are then scanned through their fields). Called by static
 * layout (statics.c). An error means out of memory. */
IRON_API iron_result_t iron_gc_type_prepare_statics(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* Whether the static data of type may hold references, so the collector must scan it: IRON_FALSE only when its
 * statics descriptor shows none. */
IRON_API iron_bool iron_gc_statics_have_references(const iron_runtime_type_t *type);

/* Frees what the collector built for type (its GC descriptors); called by the type loader when it frees the type, with
 * the domain's allocator. */
IRON_API void iron_gc_type_release(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* Sets the embedder's root scanner (iron_gc_root_scanner_fn). */
IRON_API void iron_gc_set_root_scanner(iron_gc_t *gc, iron_gc_root_scanner_fn scanner, void *user_data);

#endif /* IRON_GC_H */
