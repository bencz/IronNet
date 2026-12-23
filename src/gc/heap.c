/*
 * IronNet CLR Interpreter
 * heap.c - The small-object heap: arenas, chunks, blocks of one size class and the chunk map
 */

#include "heap.h"
#include "iron/exec.h"
#include <string.h>

/* Arenas are reserved at once and committed chunk by chunk (design/gc.md section 4.1). */
#define HEAP_ARENA_SIZE (sizeof(void *) > 4 ? (iron_size)64 << 20 : (iron_size)16 << 20)
#define HEAP_ARENA_CHUNKS (HEAP_ARENA_SIZE / IRON_GC_CHUNK_SIZE)

/* The chunk map (section 4.2): a top-level table indexed by the address bits above HEAP_MAP_LOW_BITS + the chunk shift,
 * whose entries are tables of 2^HEAP_MAP_LOW_BITS chunk pointers (4 GiB of address space each), allocated when a chunk
 * in their range is first mapped. HEAP_ADDRESS_BITS is the address width user space has on the supported 64-bit
 * systems; an arena reserved above it is released, and the objects go to gc.c's allocation one by one. */
#define HEAP_ADDRESS_BITS (sizeof(void *) > 4 ? 48u : 32u)
#define HEAP_MAP_LOW_BITS 12u
#define HEAP_MAP_LOW_COUNT ((iron_size)1 << HEAP_MAP_LOW_BITS)
#define HEAP_MAP_TOP_COUNT ((iron_size)1 << (HEAP_ADDRESS_BITS - IRON_GC_CHUNK_SHIFT - HEAP_MAP_LOW_BITS))

#define HEAP_HEADER_SIZE ((iron_u32)sizeof(iron_gc_header_t))

/* A block of IRON_GC_BLOCK_SIZE bytes. A block with cells holds cells of one class; the first used of them have been
 * handed out, and of those the free ones (IRON_GC_FREE_CELL) are linked through their header's next field. */
typedef struct heap_block {
    iron_u8 *start;
    iron_gc_header_t *free;
    struct heap_block *next;        /* on the empty list, or on the available list of its class */
    iron_u32 cell_size;             /* 0: the block holds no cells */
    iron_u32 cell_magic;            /* see heap_cell_index */
    iron_u32 cell_count;
    iron_u32 used;
    iron_u32 size_class;
    iron_bool zeroed;               /* the cells from used on read as zero */
} heap_block_t;

typedef struct heap_chunk {
    iron_u8 *base;
    struct heap_chunk *next;        /* every chunk of the heap */
    heap_block_t blocks[IRON_GC_BLOCKS_PER_CHUNK];
} heap_chunk_t;

typedef struct heap_arena {
    iron_u8 *base;
    iron_size chunks_used;          /* chunks committed from base on */
    struct heap_arena *next;
} heap_arena_t;

struct iron_gc_heap {
    heap_chunk_t ***map;            /* HEAP_MAP_TOP_COUNT entries, from the platform: zero until written */
    iron_size map_bytes;
    heap_arena_t *arenas;
    heap_chunk_t *chunks;
    heap_block_t *current[IRON_GC_CLASS_COUNT + 1];     /* the block each class allocates from */
    heap_block_t *available[IRON_GC_CLASS_COUNT + 1];   /* other blocks of the class with free cells */
    heap_block_t *empty;
    iron_bool cannot_grow;          /* a reservation or a commit failed: no further attempt */
};

/* The chunk holding address; NULL when address is not in the heap. Two loads after the width test. */
static heap_chunk_t *heap_chunk_of(const struct iron_gc_heap *heap, uintptr_t address)
{
    iron_u64 value = (iron_u64)address;
    heap_chunk_t **low;

    if ((value >> HEAP_ADDRESS_BITS) != 0) {
        return NULL;
    }
    low = heap->map[value >> (IRON_GC_CHUNK_SHIFT + HEAP_MAP_LOW_BITS)];
    return low ? low[(value >> IRON_GC_CHUNK_SHIFT) & (HEAP_MAP_LOW_COUNT - 1u)] : NULL;
}

static heap_block_t *heap_block_of(heap_chunk_t *chunk, uintptr_t address)
{
    return &chunk->blocks[(address - (uintptr_t)chunk->base) >> IRON_GC_BLOCK_SHIFT];
}

/* offset / cell_size computed as (offset * magic) >> 32 with magic = 2^32 / cell_size + 1, exact for offsets and cell
 * sizes below 2^16. */
static iron_u32 heap_cell_index(const heap_block_t *block, iron_u32 offset)
{
    return (iron_u32)(((iron_u64)offset * block->cell_magic) >> 32);
}

iron_bool iron_gc_heap_create(iron_gc_t *gc)
{
    struct iron_gc_heap *heap;
    iron_platform_info_t info;
    iron_size bytes;

    heap = (struct iron_gc_heap *)iron_alloc(gc->allocator, sizeof(*heap));
    if (!heap) {
        return IRON_FALSE;
    }
    memset(heap, 0, sizeof(*heap));
    iron_get_platform_info(&info);
    bytes = HEAP_MAP_TOP_COUNT * sizeof(*heap->map);
    bytes = (bytes + info.page_size - 1u) / info.page_size * info.page_size;
    heap->map = (heap_chunk_t ***)iron_platform_reserve(bytes, info.page_size);
    if (heap->map && !iron_platform_commit(heap->map, bytes)) {
        iron_platform_release(heap->map, bytes);
        heap->map = NULL;
    }
    if (!heap->map) {
        iron_free(gc->allocator, heap, sizeof(*heap));
        return IRON_FALSE;
    }
    heap->map_bytes = bytes;
    iron_gc_leak_roots_add(heap->map, bytes);
    gc->heap = heap;
    return IRON_TRUE;
}

/* Reserves a new arena; NULL when the platform cannot, or gives one above HEAP_ADDRESS_BITS. */
static heap_arena_t *heap_add_arena(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_arena_t *arena;
    iron_u8 *base;

    base = (iron_u8 *)iron_platform_reserve(HEAP_ARENA_SIZE, IRON_GC_CHUNK_SIZE);
    if (!base) {
        return NULL;
    }
    if (((iron_u64)((uintptr_t)base + (HEAP_ARENA_SIZE - 1u)) >> HEAP_ADDRESS_BITS) != 0 ||
        !(arena = (heap_arena_t *)iron_alloc(gc->allocator, sizeof(*arena)))) {
        iron_platform_release(base, HEAP_ARENA_SIZE);
        return NULL;
    }
    iron_gc_leak_roots_add(base, HEAP_ARENA_SIZE);
    arena->base = base;
    arena->chunks_used = 0;
    arena->next = heap->arenas;
    heap->arenas = arena;
    return arena;
}

/* Commits the next chunk of an arena, maps it and puts its blocks on the empty list; IRON_FALSE when out of memory. */
static iron_bool heap_add_chunk(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_arena_t *arena = heap->arenas;
    heap_chunk_t **low;
    heap_chunk_t *chunk;
    iron_u64 address;
    iron_size index;

    if (!arena || arena->chunks_used == HEAP_ARENA_CHUNKS) {
        arena = heap_add_arena(gc);
        if (!arena) {
            return IRON_FALSE;
        }
    }
    chunk = (heap_chunk_t *)iron_alloc(gc->allocator, sizeof(*chunk));
    if (!chunk) {
        return IRON_FALSE;
    }
    memset(chunk, 0, sizeof(*chunk));
    chunk->base = arena->base + arena->chunks_used * IRON_GC_CHUNK_SIZE;
    address = (iron_u64)(uintptr_t)chunk->base;
    low = heap->map[address >> (IRON_GC_CHUNK_SHIFT + HEAP_MAP_LOW_BITS)];
    if (!low) {
        low = (heap_chunk_t **)iron_alloc(gc->allocator, HEAP_MAP_LOW_COUNT * sizeof(*low));
        if (!low) {
            iron_free(gc->allocator, chunk, sizeof(*chunk));
            return IRON_FALSE;
        }
        memset((void *)low, 0, HEAP_MAP_LOW_COUNT * sizeof(*low));
        heap->map[address >> (IRON_GC_CHUNK_SHIFT + HEAP_MAP_LOW_BITS)] = low;
    }
    if (!iron_platform_commit(chunk->base, IRON_GC_CHUNK_SIZE)) {
        iron_free(gc->allocator, chunk, sizeof(*chunk));
        return IRON_FALSE;
    }
    arena->chunks_used++;
    for (index = IRON_GC_BLOCKS_PER_CHUNK; index-- != 0;) {
        heap_block_t *block = &chunk->blocks[index];

        block->start = chunk->base + index * IRON_GC_BLOCK_SIZE;
        block->zeroed = IRON_TRUE;
        block->next = heap->empty;
        heap->empty = block;
    }
    low[(address >> IRON_GC_CHUNK_SHIFT) & (HEAP_MAP_LOW_COUNT - 1u)] = chunk;
    chunk->next = heap->chunks;
    heap->chunks = chunk;
    return IRON_TRUE;
}

static void heap_block_format(heap_block_t *block, unsigned size_class)
{
    iron_u32 cell_size = (iron_u32)iron_gc_class_size(size_class);

    block->cell_size = cell_size;
    block->cell_magic = (iron_u32)((((iron_u64)1) << 32) / cell_size + 1u);
    block->cell_count = (iron_u32)(IRON_GC_BLOCK_SIZE / cell_size);
    block->used = 0;
    block->free = NULL;
    block->size_class = size_class;
}

iron_gc_header_t *iron_gc_heap_alloc(iron_gc_t *gc, iron_size size, iron_size *charged)
{
    struct iron_gc_heap *heap = gc->heap;
    unsigned size_class;

    if (!heap) {
        return NULL;
    }
    size_class = iron_gc_size_class(size);
    for (;;) {
        heap_block_t *block = heap->current[size_class];

        if (block) {
            iron_gc_header_t *cell = block->free;

            if (cell) {
                block->free = cell->next;
                memset(cell, 0, block->cell_size);
                *charged = block->cell_size;
                return cell;
            }
            if (block->used < block->cell_count) {
                cell = (iron_gc_header_t *)(block->start + (iron_size)block->used * block->cell_size);
                block->used++;
                if (!block->zeroed) {
                    memset(cell, 0, block->cell_size);
                }
                *charged = block->cell_size;
                return cell;
            }
        }
        block = heap->available[size_class];
        if (block) {
            heap->available[size_class] = block->next;
        } else {
            if (!heap->empty && (heap->cannot_grow || !heap_add_chunk(gc))) {
                heap->cannot_grow = IRON_TRUE;
                return NULL;
            }
            block = heap->empty;
            heap->empty = block->next;
            heap_block_format(block, size_class);
        }
        block->next = NULL;
        heap->current[size_class] = block;
    }
}

iron_gc_header_t *iron_gc_heap_object_start(const iron_gc_t *gc, const void *object)
{
    heap_chunk_t *chunk;
    heap_block_t *block;
    iron_gc_header_t *header;
    iron_u32 offset;
    iron_u32 cell;

    /* Located from the header's last byte: the payload of an empty object in the last cell of a block that its cells
     * fill exactly starts at the next block. */
    if (!gc->heap || !object || !(chunk = heap_chunk_of(gc->heap, (uintptr_t)object - 1u))) {
        return NULL;
    }
    block = heap_block_of(chunk, (uintptr_t)object - 1u);
    offset = (iron_u32)((uintptr_t)object - (uintptr_t)block->start);
    if (block->cell_size == 0 || offset < HEAP_HEADER_SIZE) {
        return NULL;
    }
    cell = heap_cell_index(block, offset - HEAP_HEADER_SIZE);
    if (cell >= block->used) {
        return NULL;
    }
    header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);
    if ((const void *)(header + 1) != object || (header->flags & IRON_GC_FREE_CELL) != 0) {
        return NULL;
    }
    return header;
}

/* The live object whose cell holds address at least first bytes past the cell's start; NULL otherwise. Sets *in_heap,
 * when given, if address lies in a chunk. */
static void *heap_object_in_cell(const struct iron_gc_heap *heap, uintptr_t address, iron_u32 first, iron_bool *in_heap)
{
    heap_chunk_t *chunk = heap_chunk_of(heap, address);
    heap_block_t *block;
    iron_gc_header_t *header;
    iron_u32 offset;
    iron_u32 cell;

    if (!chunk) {
        return NULL;
    }
    if (in_heap) {
        *in_heap = IRON_TRUE;
    }
    block = heap_block_of(chunk, address);
    if (block->cell_size == 0) {
        return NULL;
    }
    offset = (iron_u32)(address - (uintptr_t)block->start);
    cell = heap_cell_index(block, offset);
    if (cell >= block->used || offset - cell * block->cell_size < first) {
        return NULL;
    }
    header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);
    return (header->flags & IRON_GC_FREE_CELL) != 0 ? NULL : (void *)(header + 1);
}

/* An address in a cell's header can only be the end of an object: of the previous cell's, or of this cell's own when
 * its payload is empty. So the byte before it decides, which may be the last byte of a header; that also covers the
 * end of a block's last cell, of a block's last used cell, and of a chunk. Only that byte tells whether the heap owns
 * address: the base of a chunk may be the end of an object allocated one by one just below it. */
void *iron_gc_heap_object_at(const iron_gc_t *gc, const void *address, iron_bool *in_heap)
{
    void *object;

    *in_heap = IRON_FALSE;
    if (!gc->heap || !address) {
        return NULL;
    }
    object = heap_object_in_cell(gc->heap, (uintptr_t)address, HEAP_HEADER_SIZE, NULL);
    if (!object) {
        object = heap_object_in_cell(gc->heap, (uintptr_t)address - 1u, HEAP_HEADER_SIZE - 1u, in_heap);
    }
    return object;
}

void iron_gc_heap_for_each(iron_gc_t *gc, void (*visit)(iron_gc_t *gc, iron_gc_header_t *header))
{
    heap_chunk_t *chunk;

    if (!gc->heap) {
        return;
    }
    for (chunk = gc->heap->chunks; chunk; chunk = chunk->next) {
        iron_size index;

        for (index = 0; index < IRON_GC_BLOCKS_PER_CHUNK; index++) {
            heap_block_t *block = &chunk->blocks[index];
            iron_u32 cell;

            for (cell = 0; block->cell_size != 0 && cell < block->used; cell++) {
                iron_gc_header_t *header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);

                if ((header->flags & IRON_GC_FREE_CELL) == 0) {
                    visit(gc, header);
                }
            }
        }
    }
}

/* Rebuilds the free list of a block with cells from its marks; returns how many cells are live. */
static iron_u32 heap_sweep_block(iron_gc_t *gc, heap_block_t *block)
{
    iron_gc_header_t **tail = &block->free;
    iron_u32 live = 0;
    iron_u32 cell;

    for (cell = 0; cell < block->used; cell++) {
        iron_gc_header_t *header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);

        if ((header->flags & IRON_GC_FREE_CELL) == 0) {
            if (header->mark == gc->collection_generation) {
                live++;
                continue;
            }
            iron_monitor_destroy_object(gc->exec_ctx, header + 1);
            gc->stats.total_freed += block->cell_size;
            gc->stats.current_heap_size -= block->cell_size;
            gc->stats.object_count--;
            header->type = NULL;
            header->flags = IRON_GC_FREE_CELL;
        }
        *tail = header;
        tail = &header->next;
    }
    *tail = NULL;
    return live;
}

void iron_gc_heap_sweep(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_chunk_t *chunk;

    if (!heap) {
        return;
    }
    memset((void *)heap->current, 0, sizeof(heap->current));
    memset((void *)heap->available, 0, sizeof(heap->available));
    for (chunk = heap->chunks; chunk; chunk = chunk->next) {
        iron_size index;

        for (index = 0; index < IRON_GC_BLOCKS_PER_CHUNK; index++) {
            heap_block_t *block = &chunk->blocks[index];

            if (block->cell_size == 0) {
                continue;
            }
            if (heap_sweep_block(gc, block) == 0) {
                block->cell_size = 0;
                block->size_class = 0;
                block->used = 0;
                block->free = NULL;
                block->zeroed = IRON_FALSE;
                block->next = heap->empty;
                heap->empty = block;
            } else if (block->free || block->used < block->cell_count) {
                block->next = heap->available[block->size_class];
                heap->available[block->size_class] = block;
            }
        }
    }
}

static void heap_destroy_object(iron_gc_t *gc, iron_gc_header_t *header)
{
    iron_monitor_destroy_object(gc->exec_ctx, header + 1);
    gc->stats.object_count--;
}

iron_u32 iron_gc_heap_destroy(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    iron_u32 before = gc->stats.object_count;
    iron_size index;

    if (!heap) {
        return 0;
    }
    iron_gc_heap_for_each(gc, heap_destroy_object);
    while (heap->chunks) {
        heap_chunk_t *chunk = heap->chunks;

        heap->chunks = chunk->next;
        iron_free(gc->allocator, chunk, sizeof(*chunk));
    }
    while (heap->arenas) {
        heap_arena_t *arena = heap->arenas;

        heap->arenas = arena->next;
        iron_gc_leak_roots_remove(arena->base, HEAP_ARENA_SIZE);
        iron_platform_release(arena->base, HEAP_ARENA_SIZE);
        iron_free(gc->allocator, arena, sizeof(*arena));
    }
    for (index = 0; index < HEAP_MAP_TOP_COUNT; index++) {
        if (heap->map[index]) {
            iron_free(gc->allocator, (void *)heap->map[index], HEAP_MAP_LOW_COUNT * sizeof(*heap->map[index]));
        }
    }
    iron_gc_leak_roots_remove(heap->map, heap->map_bytes);
    iron_platform_release(heap->map, heap->map_bytes);
    iron_free(gc->allocator, heap, sizeof(*heap));
    gc->heap = NULL;
    return before - gc->stats.object_count;
}
