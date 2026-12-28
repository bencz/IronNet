/*
 * IronNet CLR Interpreter
 * heap.c - The managed heap: arenas, chunks of cells or page spans, large objects and the chunk map
 */

#include "heap.h"
#include "iron/compiler.h"
#include "iron/exec.h"
#include <limits.h>
#include <string.h>

/* Arenas are reserved at once and committed chunk by chunk (design/gc.md section 4.1). */
#define HEAP_ARENA_SIZE (sizeof(void *) > 4 ? (iron_size)64 << 20 : (iron_size)16 << 20)
#define HEAP_ARENA_CHUNKS (HEAP_ARENA_SIZE / IRON_GC_CHUNK_SIZE)

/* The chunk map (section 4.2): a top-level table indexed by the address bits above HEAP_MAP_LOW_BITS + the chunk shift,
 * whose entries are tables of 2^HEAP_MAP_LOW_BITS chunk pointers (4 GiB of address space each), allocated when a chunk
 * in their range is first mapped. HEAP_ADDRESS_BITS is the address width user space has on the supported 64-bit
 * systems; memory reserved above it is released and holds no object. */
#define HEAP_ADDRESS_BITS (sizeof(void *) > 4 ? 48u : 32u)
#define HEAP_MAP_LOW_BITS 12u
#define HEAP_MAP_LOW_COUNT ((iron_size)1 << HEAP_MAP_LOW_BITS)
#define HEAP_MAP_TOP_COUNT ((iron_size)1 << (HEAP_ADDRESS_BITS - IRON_GC_CHUNK_SHIFT - HEAP_MAP_LOW_BITS))

/* Objects above IRON_GC_SMALL_LIMIT and up to HEAP_LARGE_LIMIT bytes, header included, take a span of the collector's
 * 4 KiB pages in a paged chunk (section 4.6); larger ones get a reservation of whole chunks of their own. */
#define HEAP_PAGE_SHIFT 12u
#define HEAP_PAGE_SIZE ((iron_size)1 << HEAP_PAGE_SHIFT)
#define HEAP_PAGES_PER_CHUNK (IRON_GC_CHUNK_SIZE / HEAP_PAGE_SIZE)
#define HEAP_PAGE_FREE 0xFFFFu
#define HEAP_LARGE_LIMIT ((iron_size)256 << 10)

#define HEAP_HEADER_SIZE ((iron_u32)sizeof(iron_gc_header_t))

/* Mark bits (section 4.3), in arrays of words addressed by index, so their meaning does not depend on byte order: one
 * per cell of a block, one per page of a paged chunk (set at a span's first page), one per large object. A block has
 * room for the bits of its smallest cells, those of the first size class (IRON_GC_MIN_CELL_SIZE). */
#define HEAP_WORD_BITS (sizeof(uintptr_t) * CHAR_BIT)
#define HEAP_BLOCK_MARK_WORDS ((IRON_GC_BLOCK_SIZE / IRON_GC_MIN_CELL_SIZE + HEAP_WORD_BITS - 1u) / HEAP_WORD_BITS)
#define HEAP_CHUNK_MARK_BYTES (IRON_GC_BLOCKS_PER_CHUNK * HEAP_BLOCK_MARK_WORDS * sizeof(uintptr_t))
#define HEAP_PAGE_MARK_WORDS (HEAP_PAGES_PER_CHUNK / HEAP_WORD_BITS)

/* A block of IRON_GC_BLOCK_SIZE bytes. A block with cells holds cells of one class; the first used of them have been
 * handed out, and of those the free ones (a NULL type) are linked through their header's sync word. */
typedef struct heap_block {
    iron_u8 *start;
    iron_gc_header_t *free;
    uintptr_t *marks;               /* HEAP_BLOCK_MARK_WORDS words of the chunk's small_marks, by cell index */
    struct heap_block *next;        /* on the empty list, or on the available list of its class */
    iron_u32 cell_size;             /* 0: the block holds no cells */
    iron_u32 cell_magic;            /* see heap_cell_index */
    iron_u32 cell_count;
    iron_u32 used;
    iron_u32 size_class;
    iron_bool zeroed;               /* the cells from used on read as zero */
} heap_block_t;

/* What a chunk descriptor describes. Only SMALL, PAGED and LARGE chunks are in the chunk map. */
typedef enum heap_chunk_kind {
    HEAP_CHUNK_FREE,                /* not committed: reads as zero once committed */
    HEAP_CHUNK_EMPTY,               /* committed and unused, kept for reuse (iron_gc_config_t.retained_chunks) */
    HEAP_CHUNK_LOST,                /* a decommit failed and left it in an unknown state: released with its arena */
    HEAP_CHUNK_SMALL,
    HEAP_CHUNK_PAGED,
    HEAP_CHUNK_LARGE
} heap_chunk_kind_t;

typedef struct heap_chunk {
    iron_u8 *base;
    struct heap_chunk *next;        /* PAGED: the next paged chunk; LARGE: the next large object */
    uintptr_t *small_marks;         /* the blocks' mark bits, allocated when the chunk first holds cells; zero between
                                     * collections */
    iron_u8 kind;
    union {
        heap_block_t blocks[IRON_GC_BLOCKS_PER_CHUNK];
        struct {
            iron_u16 span_start[HEAP_PAGES_PER_CHUNK];  /* the first page of the span holding each page, or HEAP_PAGE_FREE */
            iron_u16 span_pages[HEAP_PAGES_PER_CHUNK];  /* at the first page of a span: its length in pages */
            iron_u32 free_pages;
            iron_u32 clean_from;    /* the pages from this one on read as zero */
            iron_u32 longest_free;  /* the longest run of free pages */
            uintptr_t marks[HEAP_PAGE_MARK_WORDS];
        } paged;
        struct {
            iron_size reserved;     /* a multiple of IRON_GC_CHUNK_SIZE; every chunk of it maps to this descriptor */
            iron_size committed;    /* the object rounded up to the system's pages */
            uintptr_t marked;       /* the mark bit, in bit 0 */
        } large;
    } u;
} heap_chunk_t;

typedef struct heap_arena {
    iron_u8 *base;
    iron_size chunks_used;          /* chunks carved from base on; the others have never been committed */
    struct heap_arena *next;
    heap_chunk_t chunks[HEAP_ARENA_CHUNKS];
} heap_arena_t;

struct iron_gc_heap {
    heap_chunk_t ***map;            /* HEAP_MAP_TOP_COUNT entries, from the platform: zero until written */
    iron_size map_bytes;
    iron_size page_size;            /* the system's */
    heap_arena_t *arenas;
    heap_chunk_t *paged;
    heap_chunk_t *large;
    heap_block_t *current[IRON_GC_CLASS_COUNT + 1];     /* the block each class allocates from */
    heap_block_t *available[IRON_GC_CLASS_COUNT + 1];   /* other blocks of the class with free cells */
    heap_block_t *empty;
};

/* size rounded up to a multiple of unit (a power of two); 0 when that overflows. */
static iron_size heap_round_up(iron_size size, iron_size unit)
{
    return size > (iron_size)-1 - (unit - 1u) ? 0 : (size + unit - 1u) & ~(unit - 1u);
}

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

/* Whether [base, base + size) lies below HEAP_ADDRESS_BITS, where the map can describe it. */
static iron_bool heap_addressable(const iron_u8 *base, iron_size size)
{
    return ((iron_u64)((uintptr_t)base + (size - 1u)) >> HEAP_ADDRESS_BITS) == 0;
}

/* Points the map entries of the chunks of [base, base + size) at chunk, or clears them when chunk is NULL; IRON_FALSE
 * when a second-level table cannot be allocated, with no entry changed. */
static iron_bool heap_map(iron_gc_t *gc, iron_u8 *base, iron_size size, heap_chunk_t *chunk)
{
    struct iron_gc_heap *heap = gc->heap;
    iron_u64 first = (iron_u64)(uintptr_t)base >> IRON_GC_CHUNK_SHIFT;
    iron_u64 count = size >> IRON_GC_CHUNK_SHIFT;
    iron_u64 index;

    for (index = first; chunk && index < first + count; index++) {
        heap_chunk_t ***top = &heap->map[index >> HEAP_MAP_LOW_BITS];

        if (!*top) {
            *top = (heap_chunk_t **)iron_alloc(gc->allocator, HEAP_MAP_LOW_COUNT * sizeof(**top));
            if (!*top) {
                return IRON_FALSE;
            }
            memset((void *)*top, 0, HEAP_MAP_LOW_COUNT * sizeof(**top));
        }
    }
    for (index = first; index < first + count; index++) {
        heap_chunk_t **low = heap->map[index >> HEAP_MAP_LOW_BITS];

        if (low) {
            low[index & (HEAP_MAP_LOW_COUNT - 1u)] = chunk;
        }
    }
    return IRON_TRUE;
}

static heap_block_t *heap_block_of(heap_chunk_t *chunk, uintptr_t address)
{
    return &chunk->u.blocks[(address - (uintptr_t)chunk->base) >> IRON_GC_BLOCK_SHIFT];
}

/* offset / cell_size computed as (offset * magic) >> 32 with magic = 2^32 / cell_size + 1, exact for offsets and cell
 * sizes below 2^16. */
static iron_u32 heap_cell_index(const heap_block_t *block, iron_u32 offset)
{
    return (iron_u32)(((iron_u64)offset * block->cell_magic) >> 32);
}

/* The header of the span of a paged chunk that holds page, or NULL when the page is free. */
static iron_gc_header_t *heap_span_at(heap_chunk_t *chunk, iron_size page)
{
    iron_u16 start = chunk->u.paged.span_start[page];

    return start == HEAP_PAGE_FREE ? NULL : (iron_gc_header_t *)(chunk->base + ((iron_size)start << HEAP_PAGE_SHIFT));
}

static iron_bool heap_bit_test(const uintptr_t *words, iron_size index)
{
    return ((words[index / HEAP_WORD_BITS] >> (index % HEAP_WORD_BITS)) & 1u) != 0;
}

/* The longest run of free pages of a paged chunk, found by stepping over its spans. */
static iron_u32 heap_longest_free(const heap_chunk_t *chunk)
{
    iron_size longest = 0;
    iron_size run = 0;
    iron_size page = 0;

    while (page < HEAP_PAGES_PER_CHUNK) {
        if (chunk->u.paged.span_start[page] == HEAP_PAGE_FREE) {
            run++;
            page++;
            continue;
        }
        if (run > longest) {
            longest = run;
        }
        run = 0;
        page += chunk->u.paged.span_pages[page];
    }
    return (iron_u32)(run > longest ? run : longest);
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
    heap->page_size = info.page_size;
    bytes = heap_round_up(HEAP_MAP_TOP_COUNT * sizeof(*heap->map), heap->page_size);
    heap->map = (heap_chunk_t ***)iron_platform_reserve(bytes, heap->page_size);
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
    iron_size index;

    base = (iron_u8 *)iron_platform_reserve(HEAP_ARENA_SIZE, IRON_GC_CHUNK_SIZE);
    if (!base) {
        return NULL;
    }
    if (!heap_addressable(base, HEAP_ARENA_SIZE) || !(arena = (heap_arena_t *)iron_alloc(gc->allocator, sizeof(*arena)))) {
        iron_platform_release(base, HEAP_ARENA_SIZE);
        return NULL;
    }
    memset(arena, 0, sizeof(*arena));
    iron_gc_leak_roots_add(base, HEAP_ARENA_SIZE);
    arena->base = base;
    for (index = 0; index < HEAP_ARENA_CHUNKS; index++) {
        arena->chunks[index].base = base + index * IRON_GC_CHUNK_SIZE;
        arena->chunks[index].kind = HEAP_CHUNK_FREE;
    }
    arena->next = heap->arenas;
    heap->arenas = arena;
    return arena;
}

static iron_bool heap_commit_chunk(iron_gc_t *gc, heap_chunk_t *chunk)
{
    if (!iron_platform_commit(chunk->base, IRON_GC_CHUNK_SIZE)) {
        return IRON_FALSE;
    }
    chunk->kind = HEAP_CHUNK_EMPTY;
    gc->stats.committed_heap_size += IRON_GC_CHUNK_SIZE;
    return IRON_TRUE;
}

/* A committed chunk that is not in use, mapped to its own descriptor with kind, and in *zeroed whether it reads as
 * zero; NULL when out of memory. A retained chunk comes first, then a decommitted one, then the next chunk of an arena,
 * then a new arena. */
static heap_chunk_t *heap_take_chunk(iron_gc_t *gc, heap_chunk_kind_t kind, iron_bool *zeroed)
{
    heap_arena_t *arena;
    heap_chunk_t *chunk = NULL;
    iron_size index;

    *zeroed = IRON_FALSE;
    for (arena = gc->heap->arenas; arena && !chunk; arena = arena->next) {
        for (index = 0; index < arena->chunks_used; index++) {
            if (arena->chunks[index].kind == HEAP_CHUNK_EMPTY) {
                chunk = &arena->chunks[index];
                break;
            }
        }
    }
    for (arena = gc->heap->arenas; arena && !chunk; arena = arena->next) {
        for (index = 0; index < arena->chunks_used; index++) {
            if (arena->chunks[index].kind == HEAP_CHUNK_FREE) {
                chunk = &arena->chunks[index];
                break;
            }
        }
    }
    if (!chunk) {
        arena = gc->heap->arenas;
        while (arena && arena->chunks_used == HEAP_ARENA_CHUNKS) {
            arena = arena->next;
        }
        if (!arena && !(arena = heap_add_arena(gc))) {
            return NULL;
        }
        chunk = &arena->chunks[arena->chunks_used++];
    }
    if (chunk->kind == HEAP_CHUNK_FREE) {
        if (!heap_commit_chunk(gc, chunk)) {
            return NULL;
        }
        *zeroed = IRON_TRUE;
    }
    if (!heap_map(gc, chunk->base, IRON_GC_CHUNK_SIZE, chunk)) {
        return NULL;
    }
    chunk->kind = (iron_u8)kind;
    return chunk;
}

/* Takes a chunk for cells and puts its blocks on the empty list; IRON_FALSE when out of memory. */
static iron_bool heap_add_small_chunk(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    iron_bool zeroed;
    heap_chunk_t *chunk = heap_take_chunk(gc, HEAP_CHUNK_SMALL, &zeroed);
    iron_size index;

    if (!chunk) {
        return IRON_FALSE;
    }
    /* Kept with the chunk descriptor once allocated: the sweep leaves the bits clear. */
    if (!chunk->small_marks) {
        chunk->small_marks = (uintptr_t *)iron_alloc(gc->allocator, HEAP_CHUNK_MARK_BYTES);
        if (!chunk->small_marks) {
            (void)heap_map(gc, chunk->base, IRON_GC_CHUNK_SIZE, NULL);
            chunk->kind = HEAP_CHUNK_EMPTY;
            return IRON_FALSE;
        }
        memset(chunk->small_marks, 0, HEAP_CHUNK_MARK_BYTES);
    }
    for (index = IRON_GC_BLOCKS_PER_CHUNK; index-- != 0;) {
        heap_block_t *block = &chunk->u.blocks[index];

        memset(block, 0, sizeof(*block));
        block->start = chunk->base + index * IRON_GC_BLOCK_SIZE;
        block->marks = chunk->small_marks + index * HEAP_BLOCK_MARK_WORDS;
        block->zeroed = zeroed;
        block->next = heap->empty;
        heap->empty = block;
    }
    return IRON_TRUE;
}

static void heap_block_format(heap_block_t *block, unsigned size_class)
{
    iron_u32 cell_size = (iron_u32)iron_gc_class_size(size_class);

    block->cell_size = cell_size;
    block->cell_magic = (iron_u32)((((iron_u64)1) << 32) / cell_size + 1u);
    block->cell_count = (iron_u32)(IRON_GC_BLOCK_SIZE / cell_size);
    if (block->cell_count > HEAP_BLOCK_MARK_WORDS * HEAP_WORD_BITS) {
        iron_fail_fast("A size class is smaller than IRON_GC_MIN_CELL_SIZE, which sizes the mark bits of a block.");
    }
    block->used = 0;
    block->free = NULL;
    block->size_class = size_class;
}

/* Makes the next block of size_class current: a block of the class with free cells, or an empty block, from a new
 * chunk if needed. When neither can be had, a full collection runs (rebuilding the lists of blocks) and the search is
 * made once more (design/gc.md section 7); IRON_FALSE when it still fails. */
static IRON_NOINLINE iron_bool heap_next_block(iron_gc_t *gc, unsigned size_class)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_block_t *block = NULL;
    int attempt;

    for (attempt = 0; attempt < 2 && !block; attempt++) {
        if (attempt != 0) {
            iron_gc_collect(gc);
        }
        block = heap->available[size_class];
        if (block) {
            heap->available[size_class] = block->next;
        } else if (heap->empty || heap_add_small_chunk(gc)) {
            block = heap->empty;
            heap->empty = block->next;
            heap_block_format(block, size_class);
        }
    }
    if (!block) {
        return IRON_FALSE;
    }
    block->next = NULL;
    heap->current[size_class] = block;
    return IRON_TRUE;
}

iron_gc_header_t *iron_gc_heap_alloc(iron_gc_t *gc, iron_size size, iron_size *charged)
{
    struct iron_gc_heap *heap = gc->heap;
    unsigned size_class = iron_gc_size_class(size);

    for (;;) {
        heap_block_t *block = heap->current[size_class];

        if (block) {
            iron_gc_header_t *cell = block->free;

            if (cell) {
                block->free = (iron_gc_header_t *)cell->sync;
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
        if (!heap_next_block(gc, size_class)) {
            return NULL;
        }
    }
}

/* A span of pages pages for an object of size bytes, cleared: the first run of free pages long enough in a paged
 * chunk, or the start of a new paged chunk; NULL when out of memory. */
static iron_gc_header_t *heap_alloc_pages(iron_gc_t *gc, iron_size size, iron_size pages)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_chunk_t *chunk;
    iron_size first = 0;
    iron_size page;
    iron_size dirty;

    for (chunk = heap->paged; chunk; chunk = chunk->next) {
        iron_size run = 0;

        if (chunk->u.paged.longest_free < pages) {
            continue;
        }
        page = 0;
        while (page < HEAP_PAGES_PER_CHUNK && run < pages) {
            if (chunk->u.paged.span_start[page] != HEAP_PAGE_FREE) {
                run = 0;
                page += chunk->u.paged.span_pages[page];
            } else if (run++ == 0) {
                first = page++;
            } else {
                page++;
            }
        }
        if (run == pages) {
            break;
        }
    }
    if (!chunk) {
        iron_bool zeroed;

        chunk = heap_take_chunk(gc, HEAP_CHUNK_PAGED, &zeroed);
        if (!chunk) {
            return NULL;
        }
        for (page = 0; page < HEAP_PAGES_PER_CHUNK; page++) {
            chunk->u.paged.span_start[page] = HEAP_PAGE_FREE;
            chunk->u.paged.span_pages[page] = 0;
        }
        chunk->u.paged.free_pages = (iron_u32)HEAP_PAGES_PER_CHUNK;
        chunk->u.paged.clean_from = zeroed ? 0 : (iron_u32)HEAP_PAGES_PER_CHUNK;
        memset(chunk->u.paged.marks, 0, sizeof(chunk->u.paged.marks));
        chunk->next = heap->paged;
        heap->paged = chunk;
        first = 0;
    }
    for (page = first; page < first + pages; page++) {
        chunk->u.paged.span_start[page] = (iron_u16)first;
    }
    chunk->u.paged.span_pages[first] = (iron_u16)pages;
    chunk->u.paged.free_pages -= (iron_u32)pages;
    chunk->u.paged.longest_free = heap_longest_free(chunk);
    /* Only the pages below clean_from may hold an old object's bytes. */
    dirty = chunk->u.paged.clean_from > first ? (chunk->u.paged.clean_from - first) << HEAP_PAGE_SHIFT : 0;
    memset(chunk->base + (first << HEAP_PAGE_SHIFT), 0, dirty < size ? dirty : size);
    if (chunk->u.paged.clean_from < first + pages) {
        chunk->u.paged.clean_from = (iron_u32)(first + pages);
    }
    return (iron_gc_header_t *)(chunk->base + (first << HEAP_PAGE_SHIFT));
}

/* A reservation of whole chunks of its own for an object of size bytes, committed to committed bytes (memory the
 * platform gives as zero); NULL when out of memory. */
static iron_gc_header_t *heap_alloc_large(iron_gc_t *gc, iron_size size, iron_size committed)
{
    struct iron_gc_heap *heap = gc->heap;
    iron_size reserved = heap_round_up(size, IRON_GC_CHUNK_SIZE);
    heap_chunk_t *chunk = NULL;
    iron_u8 *base;

    if (reserved == 0 || !(base = (iron_u8 *)iron_platform_reserve(reserved, IRON_GC_CHUNK_SIZE))) {
        return NULL;
    }
    if (!heap_addressable(base, reserved) || !iron_platform_commit(base, committed) ||
        !(chunk = (heap_chunk_t *)iron_alloc(gc->allocator, sizeof(*chunk))) || !heap_map(gc, base, reserved, chunk)) {
        if (chunk) {
            iron_free(gc->allocator, chunk, sizeof(*chunk));
        }
        iron_platform_release(base, reserved);
        return NULL;
    }
    chunk->base = base;
    chunk->kind = HEAP_CHUNK_LARGE;
    chunk->u.large.reserved = reserved;
    chunk->u.large.committed = committed;
    chunk->u.large.marked = 0;
    chunk->small_marks = NULL;
    chunk->next = heap->large;
    heap->large = chunk;
    iron_gc_leak_roots_add(base, committed);
    gc->stats.committed_heap_size += committed;
    return (iron_gc_header_t *)base;
}

iron_size iron_gc_heap_span_charge(const iron_gc_t *gc, iron_size size)
{
    return heap_round_up(size, size <= HEAP_LARGE_LIMIT ? HEAP_PAGE_SIZE : gc->heap->page_size);
}

IRON_NOINLINE iron_gc_header_t *iron_gc_heap_alloc_span(iron_gc_t *gc, iron_size size, iron_size *charged)
{
    iron_size charge = iron_gc_heap_span_charge(gc, size);
    iron_gc_header_t *header = NULL;
    int attempt;

    for (attempt = 0; charge != 0 && attempt < 2 && !header; attempt++) {
        if (attempt != 0) {
            iron_gc_collect(gc);
        }
        if (size <= HEAP_LARGE_LIMIT) {
            header = heap_alloc_pages(gc, size, charge >> HEAP_PAGE_SHIFT);
        } else {
            header = heap_alloc_large(gc, size, charge);
        }
    }
    *charged = charge;
    return header;
}

/* The header of object when object is the payload of a live object of the heap, with its mark bit: bit *index of the
 * words at *marks; NULL otherwise. */
static iron_gc_header_t *heap_locate(const struct iron_gc_heap *heap, const void *object, uintptr_t **marks, iron_size *index)
{
    heap_chunk_t *chunk;
    heap_block_t *block;
    iron_gc_header_t *header;
    iron_u32 offset;
    iron_u32 cell;

    /* Located from the header's last byte: the payload of an empty object in the last cell of a block that its cells
     * fill exactly starts at the next block. */
    if (!heap || !object || !(chunk = heap_chunk_of(heap, (uintptr_t)object - 1u))) {
        return NULL;
    }
    if (chunk->kind == HEAP_CHUNK_PAGED) {
        header = heap_span_at(chunk, ((uintptr_t)object - 1u - (uintptr_t)chunk->base) >> HEAP_PAGE_SHIFT);
        if (!header || (const void *)(header + 1) != object) {
            return NULL;
        }
        *marks = chunk->u.paged.marks;
        *index = ((uintptr_t)header - (uintptr_t)chunk->base) >> HEAP_PAGE_SHIFT;
        return header;
    }
    if (chunk->kind == HEAP_CHUNK_LARGE) {
        header = (iron_gc_header_t *)chunk->base;
        if ((const void *)(header + 1) != object) {
            return NULL;
        }
        *marks = &chunk->u.large.marked;
        *index = 0;
        return header;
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
    if ((const void *)(header + 1) != object || !header->type) {
        return NULL;
    }
    *marks = block->marks;
    *index = cell;
    return header;
}

iron_gc_header_t *iron_gc_heap_object_start(const iron_gc_t *gc, const void *object)
{
    uintptr_t *marks;
    iron_size index;

    return heap_locate(gc->heap, object, &marks, &index);
}

iron_gc_heap_mark_state_t iron_gc_heap_mark_state(const iron_gc_t *gc, const void *object)
{
    uintptr_t *marks;
    iron_size index;

    if (!heap_locate(gc->heap, object, &marks, &index)) {
        return IRON_GC_HEAP_NOT_OBJECT;
    }
    return heap_bit_test(marks, index) ? IRON_GC_HEAP_MARKED : IRON_GC_HEAP_UNMARKED;
}

iron_gc_heap_mark_state_t iron_gc_heap_mark(iron_gc_t *gc, const void *object)
{
    uintptr_t *marks;
    uintptr_t bit;
    iron_size index;

    if (!heap_locate(gc->heap, object, &marks, &index)) {
        return IRON_GC_HEAP_NOT_OBJECT;
    }
    bit = (uintptr_t)1 << (index % HEAP_WORD_BITS);
    marks += index / HEAP_WORD_BITS;
    if ((*marks & bit) != 0) {
        return IRON_GC_HEAP_MARKED;
    }
    *marks |= bit;
    return IRON_GC_HEAP_UNMARKED;
}

/* The live object whose cell or span holds address at least first bytes past its start; NULL otherwise. */
static void *heap_object_in_cell(const struct iron_gc_heap *heap, uintptr_t address, iron_u32 first)
{
    heap_chunk_t *chunk = heap_chunk_of(heap, address);
    heap_block_t *block;
    iron_gc_header_t *header;
    iron_u32 offset;
    iron_u32 cell;

    if (!chunk) {
        return NULL;
    }
    if (chunk->kind == HEAP_CHUNK_PAGED) {
        header = heap_span_at(chunk, (address - (uintptr_t)chunk->base) >> HEAP_PAGE_SHIFT);
        return header && address - (uintptr_t)header >= first ? (void *)(header + 1) : NULL;
    }
    if (chunk->kind == HEAP_CHUNK_LARGE) {
        header = (iron_gc_header_t *)chunk->base;
        return address - (uintptr_t)header >= first ? (void *)(header + 1) : NULL;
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
    return header->type ? (void *)(header + 1) : NULL;
}

/* An address in an object's header can only be the end of an object: of the previous cell's or span's, or of this
 * object's own when its payload is empty. So the byte before it decides, which may be the last byte of a header; that
 * also covers the end of a block's last cell, of a block's last used cell, of a span and of a chunk. */
void *iron_gc_heap_object_at(const iron_gc_t *gc, const void *address)
{
    void *object;

    if (!gc->heap || !address) {
        return NULL;
    }
    object = heap_object_in_cell(gc->heap, (uintptr_t)address, HEAP_HEADER_SIZE);
    if (!object) {
        object = heap_object_in_cell(gc->heap, (uintptr_t)address - 1u, HEAP_HEADER_SIZE - 1u);
    }
    return object;
}

void iron_gc_heap_for_each(iron_gc_t *gc, void (*visit)(iron_gc_t *gc, iron_gc_header_t *header))
{
    heap_arena_t *arena;
    heap_chunk_t *chunk;

    for (arena = gc->heap->arenas; arena; arena = arena->next) {
        iron_size index;

        for (index = 0; index < arena->chunks_used; index++) {
            iron_size part;

            chunk = &arena->chunks[index];
            for (part = 0; chunk->kind == HEAP_CHUNK_PAGED && part < HEAP_PAGES_PER_CHUNK; part++) {
                if (chunk->u.paged.span_start[part] == part) {
                    visit(gc, heap_span_at(chunk, part));
                }
            }
            for (part = 0; chunk->kind == HEAP_CHUNK_SMALL && part < IRON_GC_BLOCKS_PER_CHUNK; part++) {
                heap_block_t *block = &chunk->u.blocks[part];
                iron_u32 cell;

                for (cell = 0; block->cell_size != 0 && cell < block->used; cell++) {
                    iron_gc_header_t *header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);

                    if (header->type) {
                        visit(gc, header);
                    }
                }
            }
        }
    }
    for (chunk = gc->heap->large; chunk; chunk = chunk->next) {
        visit(gc, (iron_gc_header_t *)chunk->base);
    }
}

/* Charges a dead object's bytes back to the statistics and destroys its monitor, if it has one. */
static void heap_free_object(iron_gc_t *gc, iron_gc_header_t *header, iron_size charged)
{
    if (iron_gc_get_sync_block(header + 1)) {
        iron_monitor_destroy_object(gc->exec_ctx, header + 1);
    }
    gc->stats.total_freed += charged;
    gc->stats.current_heap_size -= charged;
    gc->stats.object_count--;
}

/* Rebuilds the free list of a block with cells from its marks, in address order, and clears the marks; returns how many
 * cells are live. */
static iron_u32 heap_sweep_block(iron_gc_t *gc, heap_block_t *block)
{
    iron_gc_header_t *last = NULL;
    iron_u32 live = 0;
    iron_u32 cell;

    block->free = NULL;
    for (cell = 0; cell < block->used; cell++) {
        iron_gc_header_t *header = (iron_gc_header_t *)(block->start + (iron_size)cell * block->cell_size);

        if (header->type) {
            if (heap_bit_test(block->marks, cell)) {
                live++;
                continue;
            }
            heap_free_object(gc, header, block->cell_size);
            header->type = NULL;
        }
        if (last) {
            last->sync = (uintptr_t)header;
        } else {
            block->free = header;
        }
        last = header;
    }
    if (last) {
        last->sync = 0;
    }
    memset(block->marks, 0, (block->used + HEAP_WORD_BITS - 1u) / HEAP_WORD_BITS * sizeof(uintptr_t));
    return live;
}

/* Sweeps the blocks of a small chunk and lists the ones with room; IRON_FALSE when no block has a live cell, and then
 * no block is listed. */
static iron_bool heap_sweep_small(iron_gc_t *gc, heap_chunk_t *chunk)
{
    struct iron_gc_heap *heap = gc->heap;
    heap_block_t *empty = NULL;
    heap_block_t **empty_tail = &empty;
    iron_bool live = IRON_FALSE;
    iron_size index;

    for (index = 0; index < IRON_GC_BLOCKS_PER_CHUNK; index++) {
        heap_block_t *block = &chunk->u.blocks[index];

        if (block->cell_size != 0 && heap_sweep_block(gc, block) != 0) {
            live = IRON_TRUE;
            if (block->free || block->used < block->cell_count) {
                block->next = heap->available[block->size_class];
                heap->available[block->size_class] = block;
            }
            continue;
        }
        if (block->cell_size != 0) {
            block->cell_size = 0;
            block->size_class = 0;
            block->used = 0;
            block->free = NULL;
            block->zeroed = IRON_FALSE;
        }
        *empty_tail = block;
        empty_tail = &block->next;
    }
    if (live) {
        *empty_tail = heap->empty;
        heap->empty = empty;
    }
    return live;
}

/* Frees the dead spans of a paged chunk; IRON_FALSE when no span is live. */
static iron_bool heap_sweep_paged(iron_gc_t *gc, heap_chunk_t *chunk)
{
    iron_size page;

    for (page = 0; page < HEAP_PAGES_PER_CHUNK; page++) {
        iron_gc_header_t *header;
        iron_size pages;
        iron_size part;

        if (chunk->u.paged.span_start[page] != page) {
            continue;
        }
        header = heap_span_at(chunk, page);
        if (heap_bit_test(chunk->u.paged.marks, page)) {
            continue;
        }
        pages = chunk->u.paged.span_pages[page];
        heap_free_object(gc, header, pages << HEAP_PAGE_SHIFT);
        for (part = page; part < page + pages; part++) {
            chunk->u.paged.span_start[part] = HEAP_PAGE_FREE;
        }
        chunk->u.paged.span_pages[page] = 0;
        chunk->u.paged.free_pages += (iron_u32)pages;
    }
    memset(chunk->u.paged.marks, 0, sizeof(chunk->u.paged.marks));
    chunk->u.paged.longest_free = heap_longest_free(chunk);
    return chunk->u.paged.free_pages != HEAP_PAGES_PER_CHUNK;
}

/* Takes a chunk that holds no object out of the map; it stays committed while *retained allows, and is decommitted
 * otherwise. */
static void heap_retire_chunk(iron_gc_t *gc, heap_chunk_t *chunk, iron_u32 *retained)
{
    (void)heap_map(gc, chunk->base, IRON_GC_CHUNK_SIZE, NULL);
    if (*retained > 0) {
        (*retained)--;
        chunk->kind = HEAP_CHUNK_EMPTY;
        return;
    }
    /* A chunk whose decommit failed is in an unknown state: it is no longer counted as committed, never used again,
     * and released with its arena. */
    chunk->kind = iron_platform_decommit(chunk->base, IRON_GC_CHUNK_SIZE) ? HEAP_CHUNK_FREE : HEAP_CHUNK_LOST;
    gc->stats.committed_heap_size -= IRON_GC_CHUNK_SIZE;
}

static void heap_release_arena(iron_gc_t *gc, heap_arena_t *arena)
{
    iron_size index;

    for (index = 0; index < arena->chunks_used; index++) {
        if (arena->chunks[index].small_marks) {
            iron_free(gc->allocator, arena->chunks[index].small_marks, HEAP_CHUNK_MARK_BYTES);
        }
    }
    iron_gc_leak_roots_remove(arena->base, HEAP_ARENA_SIZE);
    iron_platform_release(arena->base, HEAP_ARENA_SIZE);
    iron_free(gc->allocator, arena, sizeof(*arena));
}

static void heap_release_large(iron_gc_t *gc, heap_chunk_t *chunk)
{
    (void)heap_map(gc, chunk->base, chunk->u.large.reserved, NULL);
    gc->stats.committed_heap_size -= chunk->u.large.committed;
    iron_gc_leak_roots_remove(chunk->base, chunk->u.large.committed);
    iron_platform_release(chunk->base, chunk->u.large.reserved);
    iron_free(gc->allocator, chunk, sizeof(*chunk));
}

void iron_gc_heap_sweep(iron_gc_t *gc)
{
    struct iron_gc_heap *heap = gc->heap;
    iron_u32 retained = gc->config.retained_chunks;
    heap_arena_t **arena_link;
    heap_chunk_t **large_link;

    memset((void *)heap->current, 0, sizeof(heap->current));
    memset((void *)heap->available, 0, sizeof(heap->available));
    heap->empty = NULL;
    heap->paged = NULL;
    for (arena_link = &heap->arenas; *arena_link;) {
        heap_arena_t *arena = *arena_link;
        iron_bool in_use = IRON_FALSE;
        iron_size index;

        for (index = 0; index < arena->chunks_used; index++) {
            heap_chunk_t *chunk = &arena->chunks[index];

            if (chunk->kind == HEAP_CHUNK_SMALL && !heap_sweep_small(gc, chunk)) {
                heap_retire_chunk(gc, chunk, &retained);
            } else if (chunk->kind == HEAP_CHUNK_PAGED) {
                if (heap_sweep_paged(gc, chunk)) {
                    chunk->next = heap->paged;
                    heap->paged = chunk;
                } else {
                    heap_retire_chunk(gc, chunk, &retained);
                }
            } else if (chunk->kind == HEAP_CHUNK_EMPTY) {
                /* Retained by an earlier collection: kept only within this collection's allowance. */
                heap_retire_chunk(gc, chunk, &retained);
            }
            if (chunk->kind != HEAP_CHUNK_FREE && chunk->kind != HEAP_CHUNK_LOST) {
                in_use = IRON_TRUE;
            }
        }
        if (in_use) {
            arena_link = &arena->next;
        } else {
            *arena_link = arena->next;
            heap_release_arena(gc, arena);
        }
    }
    for (large_link = &heap->large; *large_link;) {
        heap_chunk_t *chunk = *large_link;
        iron_gc_header_t *header = (iron_gc_header_t *)chunk->base;

        if (chunk->u.large.marked != 0) {
            chunk->u.large.marked = 0;
            large_link = &chunk->next;
            continue;
        }
        heap_free_object(gc, header, chunk->u.large.committed);
        *large_link = chunk->next;
        heap_release_large(gc, chunk);
    }
}

static void heap_destroy_object(iron_gc_t *gc, iron_gc_header_t *header)
{
    if (iron_gc_get_sync_block(header + 1)) {
        iron_monitor_destroy_object(gc->exec_ctx, header + 1);
    }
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
    while (heap->large) {
        heap_chunk_t *chunk = heap->large;

        heap->large = chunk->next;
        heap_release_large(gc, chunk);
    }
    while (heap->arenas) {
        heap_arena_t *arena = heap->arenas;

        heap->arenas = arena->next;
        heap_release_arena(gc, arena);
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
    gc->stats.committed_heap_size = 0;
    return before - gc->stats.object_count;
}
