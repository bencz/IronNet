/*
 * IronNet CLR Interpreter
 * gc_internal.h - What the files of the collector share; not part of the embedding API
 */

#ifndef IRON_GC_INTERNAL_H
#define IRON_GC_INTERNAL_H

#include "iron/gc.h"

/* gc.c, in a collection only: marks obj and everything it reaches. Outside a collection a mark would outlive it, and
 * the next collection would not trace the children of obj. */
void iron_gc_mark(iron_gc_t *gc, void *obj);

/* gc.c: whether object is a managed object the running collection has not marked (so far). IRON_FALSE for anything
 * that is not a heap object (a type descriptor), which no collection frees. */
iron_bool iron_gc_object_is_unmarked(const iron_gc_t *gc, const void *object);

/* gc.c: the finalizer of an object of type, as its first allocation recorded it; NULL when it has none. */
iron_runtime_method_t *iron_gc_type_finalizer(const iron_gc_t *gc, const iron_runtime_type_t *type);

/* gc.c: whether GC.SuppressFinalize was called on object since its last registration came due; clears the flag. */
iron_bool iron_gc_take_finalize_suppressed(void *object);

/* finalizer.c: the finalization state, created by iron_gc_init when finalization is enabled, freed at shutdown. */
iron_result_t iron_gc_finalization_init(iron_gc_t *gc);
void iron_gc_finalization_destroy(iron_gc_t *gc);

/* finalizer.c: makes room for one registration (IRON_FALSE: out of memory); iron_gc_finalization_register then
 * records object without allocating. */
iron_bool iron_gc_finalization_reserve(iron_gc_t *gc);
void iron_gc_finalization_register(iron_gc_t *gc, void *object);

/* finalizer.c, before a collection marks: reserves the ready queue's room for every registration; when that fails,
 * the collection keeps every registered object. */
void iron_gc_finalization_prepare(iron_gc_t *gc);

/* finalizer.c, in a collection: marks the ready queue and the object being finalized (and every registered object
 * when iron_gc_finalization_prepare failed). */
void iron_gc_finalization_mark_roots(iron_gc_t *gc);

/* finalizer.c, in a collection after the weak short handles are cleared: moves the unmarked registrations to the ready
 * queue (dropping suppressed ones) and marks from them. */
void iron_gc_finalization_scan(iron_gc_t *gc);

/* finalizer.c, after a collection: starts the finalizer thread if objects are queued (retried after every collection
 * while it cannot start) and wakes it. */
void iron_gc_finalization_after_collection(iron_gc_t *gc);

/* handles.c: marks the targets of the strong and pinned handles. */
void iron_gc_handles_mark(iron_gc_t *gc);

/* handles.c: clears the weak handles of type (IRON_GC_HANDLE_WEAK or IRON_GC_HANDLE_WEAK_TRACK) whose target is
 * unmarked. */
void iron_gc_handles_clear_unmarked(iron_gc_t *gc, iron_gc_handle_type_t type);

/* handles.c: frees the handle table at shutdown. */
void iron_gc_handles_destroy(iron_gc_t *gc);

#endif /* IRON_GC_INTERNAL_H */
