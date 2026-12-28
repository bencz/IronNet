/*
 * IronNet CLR Interpreter
 * heap.h - The managed heap: arenas, chunks of cells or page spans, large objects, the chunk map; private to src/gc
 */

#ifndef IRON_GC_HEAP_H
#define IRON_GC_HEAP_H

#include "gc_internal.h"
#include <stdint.h>

/* design/gc.md sections 4.1 to 4.4 and 4.6. Chunks of 1 MiB, aligned to their size, are carved from arenas reserved at
 * once and committed chunk by chunk. A small chunk is cut into 16 blocks of 64 KiB, each holding cells of one size
 * class; a cell is an object header followed by the payload. Objects whose cell would exceed IRON_GC_SMALL_LIMIT take
 * a span of pages in a paged chunk or, above 256 KiB, a reservation of their own. Every function of this file runs
 * under the execution lock. gc->heap exists from iron_gc_init until iron_gc_shutdown; the lookups
 * (iron_gc_heap_object_start, iron_gc_heap_object_at, iron_gc_heap_mark_state) also accept a context without it and
 * find nothing, and the other functions are only reached through gc.c's entry points, which check it (gc_alloc_object,
 * iron_gc_collect). */
#define IRON_GC_CHUNK_SHIFT 20u
#define IRON_GC_CHUNK_SIZE ((iron_size)1 << IRON_GC_CHUNK_SHIFT)
#define IRON_GC_BLOCK_SHIFT 16u
#define IRON_GC_BLOCK_SIZE ((iron_size)1 << IRON_GC_BLOCK_SHIFT)
#define IRON_GC_BLOCKS_PER_CHUNK (IRON_GC_CHUNK_SIZE / IRON_GC_BLOCK_SIZE)
#define IRON_GC_SMALL_LIMIT 8192u

/* Cell sizes are multiples of the granule. Size classes: 34 on 64-bit targets, 35 on 32-bit ones, which also have
 * 16-byte cells; the tables of the build's pointer width are in size_classes.c, whose first class is
 * IRON_GC_MIN_CELL_SIZE (the size of the side mark bitmaps follows from it). */
#define IRON_GC_GRANULE 8u
#if UINTPTR_MAX > UINT32_MAX
#define IRON_GC_CLASS_COUNT 34u
#define IRON_GC_MIN_CELL_SIZE 24u
#else
#define IRON_GC_CLASS_COUNT 35u
#define IRON_GC_MIN_CELL_SIZE 16u
#endif

extern const iron_u16 iron_gc_class_sizes[IRON_GC_CLASS_COUNT + 1];
extern const iron_u8 iron_gc_size_classes[IRON_GC_SMALL_LIMIT / IRON_GC_GRANULE + 1];

/* The size class whose cells hold size bytes (header included, at most IRON_GC_SMALL_LIMIT). */
static inline unsigned iron_gc_size_class(iron_size size)
{
    return iron_gc_size_classes[(size + IRON_GC_GRANULE - 1u) / IRON_GC_GRANULE];
}

/* The cell size of a size class. */
static inline iron_size iron_gc_class_size(unsigned size_class)
{
    return iron_gc_class_sizes[size_class];
}

/* Tells the leak checker of the build that the region [memory, memory + size), reserved from the platform, holds
 * pointers to scan: managed objects are the only references to their monitors and to the native memory they own, and
 * a leak checker does not scan mapped memory by itself. LeakSanitizer builds register a root region
 * (leak_roots_lsan.c); other builds do nothing (leak_roots_none.c). cmake/IronPlatform.cmake chooses the file. */
void iron_gc_leak_roots_add(const void *memory, iron_size size);
void iron_gc_leak_roots_remove(const void *memory, iron_size size);

/* Creates the heap of gc (gc->heap); IRON_FALSE when its state cannot be allocated. */
iron_bool iron_gc_heap_create(iron_gc_t *gc);

/* Destroys every live object of the heap (their monitors) and gives its memory back; returns how many there were. */
iron_u32 iron_gc_heap_destroy(iron_gc_t *gc);

/* The bytes an object of size bytes, header included and above IRON_GC_SMALL_LIMIT, is charged: its span of 4 KiB pages
 * or, above 256 KiB, its size rounded up to the system's pages; 0 when the rounding overflows. A smaller object is
 * charged its cell, iron_gc_class_size(iron_gc_size_class(size)). */
iron_size iron_gc_heap_span_charge(const iron_gc_t *gc, iron_size size);

/* Zeroed memory for an object of size bytes, header included, at most IRON_GC_SMALL_LIMIT (iron_gc_heap_alloc) or above
 * it (iron_gc_heap_alloc_span), and the bytes it is charged in charged. When the memory cannot be had, a full collection
 * runs and the allocation is tried once more (design/gc.md section 7); NULL when it still fails. */
iron_gc_header_t *iron_gc_heap_alloc(iron_gc_t *gc, iron_size size, iron_size *charged);
iron_gc_header_t *iron_gc_heap_alloc_span(iron_gc_t *gc, iron_size size, iron_size *charged);

/* The header of object when object is the payload of a live object of the heap; NULL otherwise. */
iron_gc_header_t *iron_gc_heap_object_start(const iron_gc_t *gc, const void *object);

/* Marks live in side bitmaps (design/gc.md section 4.3) and are all clear between collections: the sweep clears them. */
typedef enum iron_gc_heap_mark_state {
    IRON_GC_HEAP_NOT_OBJECT,        /* not the payload of a live object of the heap */
    IRON_GC_HEAP_UNMARKED,
    IRON_GC_HEAP_MARKED
} iron_gc_heap_mark_state_t;

/* iron_gc_heap_mark_state gives the mark state of object; iron_gc_heap_mark marks it and gives the state it had. */
iron_gc_heap_mark_state_t iron_gc_heap_mark_state(const iron_gc_t *gc, const void *object);
iron_gc_heap_mark_state_t iron_gc_heap_mark(iron_gc_t *gc, const void *object);

/* The object whose cell or span holds address past its header, or ends at address (an end pointer, ECMA-335 II.14.4.2
 * and III.1.1.5.2); NULL otherwise. The padding after an object's payload belongs to it. */
void *iron_gc_heap_object_at(const iron_gc_t *gc, const void *address);

/* Calls visit for every live object of the heap. */
void iron_gc_heap_for_each(iron_gc_t *gc, void (*visit)(iron_gc_t *gc, iron_gc_header_t *header));

/* Frees every unmarked object (destroying its monitor when it has one) and charges it back to the statistics, and
 * clears the marks; rebuilds the lists of blocks with free cells; decommits chunks left empty beyond
 * config.retained_chunks and releases arenas and large objects left without objects. */
void iron_gc_heap_sweep(iron_gc_t *gc);

#endif /* IRON_GC_HEAP_H */
