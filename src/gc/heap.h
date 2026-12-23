/*
 * IronNet CLR Interpreter
 * heap.h - The small-object heap: arenas, chunks, blocks of one size class, the chunk map; private to src/gc
 */

#ifndef IRON_GC_HEAP_H
#define IRON_GC_HEAP_H

#include "gc_internal.h"
#include <stdint.h>

/* design/gc.md sections 4.1 to 4.4. Chunks of 1 MiB, aligned to their size, are carved from arenas reserved at once
 * and committed chunk by chunk; a chunk is cut into 16 blocks of 64 KiB, each holding cells of one size class. A cell
 * is an object header followed by the payload. Objects whose cell would exceed IRON_GC_SMALL_LIMIT are not in this
 * heap (gc.c allocates them one by one). */
#define IRON_GC_CHUNK_SHIFT 20u
#define IRON_GC_CHUNK_SIZE ((iron_size)1 << IRON_GC_CHUNK_SHIFT)
#define IRON_GC_BLOCK_SHIFT 16u
#define IRON_GC_BLOCK_SIZE ((iron_size)1 << IRON_GC_BLOCK_SHIFT)
#define IRON_GC_BLOCKS_PER_CHUNK (IRON_GC_CHUNK_SIZE / IRON_GC_BLOCK_SIZE)
#define IRON_GC_SMALL_LIMIT 8192u

/* Cell sizes are multiples of the granule. Size classes: 34 on 64-bit targets, 35 on 32-bit ones, which also have
 * 16-byte cells; the tables of the build's pointer width are in size_classes.c. */
#define IRON_GC_GRANULE 8u
#if UINTPTR_MAX > UINT32_MAX
#define IRON_GC_CLASS_COUNT 34u
#else
#define IRON_GC_CLASS_COUNT 35u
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

/* A zeroed cell for an object of size bytes, header included (at most IRON_GC_SMALL_LIMIT), and the size of the cell
 * in charged (iron_gc_class_size(iron_gc_size_class(size))); NULL when the heap cannot grow, and the caller allocates
 * the object elsewhere. Under the execution lock,
 * like every function of this file. */
iron_gc_header_t *iron_gc_heap_alloc(iron_gc_t *gc, iron_size size, iron_size *charged);

/* The header of object when object is the payload of a live cell of the heap; NULL otherwise. */
iron_gc_header_t *iron_gc_heap_object_start(const iron_gc_t *gc, const void *object);

/* The object of the heap whose cell holds address past its header, or whose cell ends at address (an end pointer,
 * ECMA-335 II.14.4.2 and III.1.1.5.2); NULL otherwise. *in_heap tells whether the byte before address lies in a chunk of
 * the heap: then no object outside the heap can contain address or end at it. */
void *iron_gc_heap_object_at(const iron_gc_t *gc, const void *address, iron_bool *in_heap);

/* Calls visit for every live object of the heap. */
void iron_gc_heap_for_each(iron_gc_t *gc, void (*visit)(iron_gc_t *gc, iron_gc_header_t *header));

/* Frees every live cell whose mark is not the current collection generation (destroying its monitor) and charges it
 * back to the statistics; rebuilds the lists of blocks with free cells. */
void iron_gc_heap_sweep(iron_gc_t *gc);

#endif /* IRON_GC_HEAP_H */
