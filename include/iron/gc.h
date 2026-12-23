/*
 * IronNet CLR Interpreter
 * gc.h - Garbage Collector interface
 * 
 * Simple mark-and-sweep GC with:
 * - Object pinning
 * - Weak references
 * - Finalization support
 * 
 * C11, with compiler-specific code behind portability wrappers
 */

#ifndef IRON_GC_H
#define IRON_GC_H

#include "platform.h"
#include "types.h"
#include "forward.h"
#include "memory.h"

/* Flags of an object header */
typedef enum iron_gc_flags {
    IRON_GC_PINNED       = 0x02,
    IRON_GC_FINALIZED    = 0x04,
    IRON_GC_NO_FINALIZE  = 0x10
} iron_gc_flags_t;

/* Header in front of every managed object; IRON_GC_HEADER and IRON_GC_OBJECT convert between the two. */
typedef struct iron_gc_header {
    iron_runtime_type_t *type;
    iron_u32 flags;
    iron_size size;                  /* payload size */
    iron_u32 mark;                   /* collection generation that last marked it */
    struct iron_gc_header *next;     /* allocation list */
    void *sync_block;                /* object monitor, allocated on first use */
} iron_gc_header_t;

#define IRON_GC_HEADER(obj) (((iron_gc_header_t *)(obj)) - 1)
#define IRON_GC_OBJECT(header) ((void *)((header) + 1))

/* ============================================================================
 * GC Configuration
 * ============================================================================ */

typedef struct iron_gc_config {
    iron_size initial_heap_size;
    iron_size max_heap_size;
    iron_size threshold;           /* Bytes allocated before collection */
    iron_bool enable_finalization;
} iron_gc_config_t;

#define IRON_GC_DEFAULT_CONFIG { \
    1024 * 1024,      /* 1MB initial */ \
    256 * 1024 * 1024, /* 256MB max */ \
    512 * 1024,       /* 512KB threshold */ \
    IRON_TRUE         /* Enable finalization */ \
}

/* ============================================================================
 * GC Statistics
 * ============================================================================ */

typedef struct iron_gc_stats {
    iron_size total_allocated;
    iron_size total_freed;
    iron_size current_heap_size;
    iron_size peak_heap_size;
    iron_u32 collection_count;
    iron_u32 object_count;
    iron_u32 finalized_count;
} iron_gc_stats_t;

/* ============================================================================
 * GC Handle Types
 * ============================================================================ */

typedef enum iron_gc_handle_type {
    IRON_GC_HANDLE_NORMAL,     /* Normal strong reference */
    IRON_GC_HANDLE_PINNED,     /* Pinned (address won't change) */
    IRON_GC_HANDLE_WEAK,       /* Weak reference (doesn't prevent collection) */
    IRON_GC_HANDLE_WEAK_TRACK  /* Weak with resurrection tracking */
} iron_gc_handle_type_t;

/* GC handle (opaque) */
typedef struct iron_gc_handle {
    void *target;
    iron_gc_handle_type_t type;
    struct iron_gc_handle *next;
} iron_gc_handle_t;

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

typedef struct iron_gc {
    iron_allocator_t *allocator;
    iron_exec_context_t *exec_ctx;
    
    /* Configuration */
    iron_gc_config_t config;
    
    /* Object lists */
    iron_gc_header_t *all_objects;
    
    /* Handles */
    iron_gc_handle_t *handles;
    
    /* Statistics */
    iron_gc_stats_t stats;
    
    /* State */
    iron_bool collection_in_progress;
    iron_u32 collection_generation;
    iron_gc_copy_source_t *copy_sources;    /* copies in progress, under the execution lock */
    iron_hashmap_t live_objects;            /* the address of every live object: validates references in O(1) */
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
    void (*scan_roots)(struct iron_gc *gc, void *user_data);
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

/* Allocate object */
IRON_API void *iron_gc_alloc_object(iron_gc_t *gc, 
                                     iron_runtime_type_t *type,
                                     iron_size size);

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

/* Allocate handle */
IRON_API iron_gc_handle_t *iron_gc_handle_alloc(iron_gc_t *gc, 
                                                 void *target,
                                                 iron_gc_handle_type_t type);

/* Free handle */
IRON_API void iron_gc_handle_free(iron_gc_t *gc, iron_gc_handle_t *handle);

/* Get target from handle */
IRON_API void *iron_gc_handle_get_target(iron_gc_handle_t *handle);

/* Set target in handle */
IRON_API void iron_gc_handle_set_target(iron_gc_handle_t *handle, void *target);

/* ============================================================================
 * Object Operations
 * ============================================================================ */

/* Get object type */
IRON_API iron_runtime_type_t *iron_gc_get_type(void *obj);

/* Get object size */
IRON_API iron_size iron_gc_get_size(void *obj);

/* Resolve an exact or interior managed address to its owning object (a walk of every object). */
IRON_API void *iron_gc_find_containing_object(const iron_gc_t *gc, const void *address);

/* owner when it is a live object whose payload holds address (its end included), else NULL; O(1). */
IRON_API void *iron_gc_object_containing(const iron_gc_t *gc, void *owner, const void *address);

/* Pin object */
IRON_API void iron_gc_pin(void *obj);

/* Unpin object */
IRON_API void iron_gc_unpin(void *obj);

/* Check if object is pinned */
IRON_API iron_bool iron_gc_is_pinned(void *obj);

/* Suppress finalization */
IRON_API void iron_gc_suppress_finalize(void *obj);

/* Re-register for finalization */
IRON_API void iron_gc_reregister_finalize(void *obj);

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

/* Marks obj and everything it reaches (called during collection) */
IRON_API void iron_gc_mark(iron_gc_t *gc, void *obj);

/* Builds the collector's descriptor of type (its reference slots) with the domain's allocator once its layout is final,
 * and those of the value types it contains; succeeds without building while the layout is provisional (the collector
 * then scans the type through its fields). Called outside collections: at allocation, when static storage is laid
 * out, and by the execution core for value types its frames hold. An error means out of memory. */
IRON_API iron_result_t iron_gc_type_prepare(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* Frees what the collector built for type (its GC descriptor); called by the type loader when it frees the type, with
 * the domain's allocator. */
IRON_API void iron_gc_type_release(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* Set root scanner callback */
IRON_API void iron_gc_set_root_scanner(iron_gc_t *gc,
                                        void (*scanner)(iron_gc_t *gc, void *data),
                                        void *user_data);

#endif /* IRON_GC_H */
