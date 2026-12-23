/*
 * IronNet CLR Interpreter
 * handles.c - The GC handle table (docs/design/gc.md, section 6.4)
 */

#include "gc_internal.h"
#include "iron/debug.h"
#include <string.h>

/* Slots of one chunk of the table. */
#define GC_HANDLE_CHUNK_SLOTS 256u

/* next_free of an allocated slot. */
#define GC_HANDLE_IN_USE UINT32_MAX

/* The first capacity of the table's array of chunks; it doubles when full. */
#define GC_HANDLE_FIRST_CHUNK_CAPACITY 4u

/* The value of a handle (iron_gc_handle_to_value) is (index + 1) << GC_HANDLE_GENERATION_BITS | generation: on 32-bit
 * targets 24 bits of slot index and 8 of generation, on 64-bit ones 32 and 32, so it fits an IntPtr and is never 0. */
#define GC_HANDLE_GENERATION_BITS (UINTPTR_MAX > UINT32_MAX ? 32u : 8u)
#define GC_HANDLE_GENERATION_MASK ((iron_u32)((((uintptr_t)1 << (GC_HANDLE_GENERATION_BITS - 1)) << 1) - 1))
#define GC_HANDLE_MAX_SLOTS ((uintptr_t)UINT32_MAX >> (32u - (sizeof(uintptr_t) * 8u - GC_HANDLE_GENERATION_BITS)))

/* A slot. Its index (chunk number * GC_HANDLE_CHUNK_SLOTS + slot number) never changes; its generation changes each
 * time it is freed, so the value of a freed handle never resolves to the slot's next handle. A free slot has a NULL
 * target, so the marker and the weak clearing need no test of the state. */
struct iron_gc_handle {
    void *target;
    iron_u32 index;
    iron_u32 next_free;    /* GC_HANDLE_IN_USE while allocated; else index + 1 of the next free slot of the kind, 0 at the end */
    iron_u32 generation;   /* masked with GC_HANDLE_GENERATION_MASK in values */
    iron_bool managed;     /* allocated for managed code (iron_gc_handle_alloc_managed): only these resolve from a value */
};

/* Chunks hold handles of one kind, so marking walks only the strong chunks and weak clearing only the weak ones.
 * A chunk never moves: handle pointers and target slots stay valid. */
typedef struct gc_handle_chunk {
    struct gc_handle_chunk *next_of_kind;
    iron_gc_handle_type_t type;
    struct iron_gc_handle slots[GC_HANDLE_CHUNK_SLOTS];
} gc_handle_chunk_t;

struct iron_gc_handle_table {
    gc_handle_chunk_t **chunks;     /* by chunk number */
    iron_u32 chunk_count;
    iron_u32 chunk_capacity;
    gc_handle_chunk_t *first_of_kind[IRON_GC_HANDLE_TYPE_COUNT];
    iron_u32 free_head[IRON_GC_HANDLE_TYPE_COUNT];   /* index + 1 of the first free slot of each kind, 0: none */
};

static struct iron_gc_handle *gc_handle_at(const struct iron_gc_handle_table *table, iron_u32 index)
{
    return &table->chunks[index / GC_HANDLE_CHUNK_SLOTS]->slots[index % GC_HANDLE_CHUNK_SLOTS];
}

/* Adds a chunk of type and links its slots into the kind's free list. */
static iron_bool gc_handle_add_chunk(iron_gc_t *gc, struct iron_gc_handle_table *table, iron_gc_handle_type_t type)
{
    gc_handle_chunk_t *chunk;
    iron_u32 first_index;
    iron_u32 slot;

    if (table->chunk_count >= (GC_HANDLE_MAX_SLOTS - 1) / GC_HANDLE_CHUNK_SLOTS) {
        return IRON_FALSE;
    }
    if (table->chunk_count == table->chunk_capacity) {
        iron_u32 capacity = table->chunk_capacity != 0 ? table->chunk_capacity * 2 : GC_HANDLE_FIRST_CHUNK_CAPACITY;
        gc_handle_chunk_t **chunks;
        iron_size bytes;

        if (capacity <= table->chunk_capacity || !iron_size_mul_add(capacity, sizeof(*chunks), 0, &bytes)) {
            return IRON_FALSE;
        }
        chunks = (gc_handle_chunk_t **)iron_realloc(gc->allocator, table->chunks, table->chunk_capacity * sizeof(*chunks), bytes);
        if (!chunks) {
            return IRON_FALSE;
        }
        table->chunks = chunks;
        table->chunk_capacity = capacity;
    }
    chunk = (gc_handle_chunk_t *)iron_alloc(gc->allocator, sizeof(*chunk));
    if (!chunk) {
        return IRON_FALSE;
    }
    chunk->type = type;
    chunk->next_of_kind = table->first_of_kind[type];
    first_index = table->chunk_count * GC_HANDLE_CHUNK_SLOTS;
    for (slot = 0; slot < GC_HANDLE_CHUNK_SLOTS; slot++) {
        chunk->slots[slot].target = NULL;
        chunk->slots[slot].index = first_index + slot;
        chunk->slots[slot].generation = 0;
        chunk->slots[slot].managed = IRON_FALSE;
        chunk->slots[slot].next_free = slot + 1 < GC_HANDLE_CHUNK_SLOTS ? first_index + slot + 2 : table->free_head[type];
    }
    table->first_of_kind[type] = chunk;
    table->free_head[type] = first_index + 1;
    table->chunks[table->chunk_count++] = chunk;
    return IRON_TRUE;
}

static iron_gc_handle_t *gc_handle_alloc(iron_gc_t *gc, void *target, iron_gc_handle_type_t type, iron_bool managed)
{
    struct iron_gc_handle_table *table;
    struct iron_gc_handle *handle;

    if (!gc || !gc->allocator || (unsigned)type >= IRON_GC_HANDLE_TYPE_COUNT) {
        return NULL;
    }
    table = gc->handles;
    if (!table) {
        table = (struct iron_gc_handle_table *)iron_alloc(gc->allocator, sizeof(*table));
        if (!table) {
            return NULL;
        }
        memset(table, 0, sizeof(*table));
        gc->handles = table;
    }
    if (table->free_head[type] == 0 && !gc_handle_add_chunk(gc, table, type)) {
        return NULL;
    }
    handle = gc_handle_at(table, table->free_head[type] - 1);
    table->free_head[type] = handle->next_free;
    handle->next_free = GC_HANDLE_IN_USE;
    handle->target = target;
    handle->managed = managed;
    return handle;
}

iron_gc_handle_t *iron_gc_handle_alloc(iron_gc_t *gc, void *target, iron_gc_handle_type_t type)
{
    return gc_handle_alloc(gc, target, type, IRON_FALSE);
}

iron_gc_handle_t *iron_gc_handle_alloc_managed(iron_gc_t *gc, void *target, iron_gc_handle_type_t type)
{
    return gc_handle_alloc(gc, target, type, IRON_TRUE);
}

void iron_gc_handle_free(iron_gc_t *gc, iron_gc_handle_t *handle)
{
    struct iron_gc_handle_table *table;
    iron_gc_handle_type_t type;

    if (!gc || !gc->handles || !handle) {
        return;
    }
    if (handle->next_free != GC_HANDLE_IN_USE) {
        IRON_ERROR_GC("GC handle %u freed twice", (unsigned)handle->index);
        return;
    }
    table = gc->handles;
    type = table->chunks[handle->index / GC_HANDLE_CHUNK_SLOTS]->type;
    handle->target = NULL;
    handle->generation++;
    handle->managed = IRON_FALSE;
    handle->next_free = table->free_head[type];
    table->free_head[type] = handle->index + 1;
}

void *iron_gc_handle_get_target(const iron_gc_handle_t *handle)
{
    return handle ? handle->target : NULL;
}

void iron_gc_handle_set_target(iron_gc_handle_t *handle, void *target)
{
    if (handle) {
        handle->target = target;
    }
}

void **iron_gc_handle_target_slot(iron_gc_handle_t *handle)
{
    return handle ? &handle->target : NULL;
}

iron_gc_handle_type_t iron_gc_handle_get_type(const iron_gc_t *gc, const iron_gc_handle_t *handle)
{
    if (!gc || !gc->handles || !handle) {
        return IRON_GC_HANDLE_NORMAL;
    }
    return gc->handles->chunks[handle->index / GC_HANDLE_CHUNK_SLOTS]->type;
}

uintptr_t iron_gc_handle_to_value(const iron_gc_handle_t *handle)
{
    if (!handle) {
        return 0;
    }
    return ((uintptr_t)handle->index + 1) << GC_HANDLE_GENERATION_BITS | (handle->generation & GC_HANDLE_GENERATION_MASK);
}

iron_gc_handle_t *iron_gc_handle_from_value(const iron_gc_t *gc, uintptr_t value)
{
    const struct iron_gc_handle_table *table;
    struct iron_gc_handle *handle;
    uintptr_t index;

    if (!gc || !(table = gc->handles) || (value >> GC_HANDLE_GENERATION_BITS) == 0) {
        return NULL;
    }
    index = (value >> GC_HANDLE_GENERATION_BITS) - 1;
    if (index / GC_HANDLE_CHUNK_SLOTS >= table->chunk_count) {
        return NULL;
    }
    handle = gc_handle_at(table, (iron_u32)index);
    if (handle->next_free != GC_HANDLE_IN_USE || !handle->managed || (handle->generation & GC_HANDLE_GENERATION_MASK) != (value & GC_HANDLE_GENERATION_MASK)) {
        return NULL;
    }
    return handle;
}

void iron_gc_handles_mark(iron_gc_t *gc)
{
    static const iron_gc_handle_type_t strong_types[] = { IRON_GC_HANDLE_NORMAL, IRON_GC_HANDLE_PINNED };
    iron_u32 kind;

    if (!gc->handles) {
        return;
    }
    for (kind = 0; kind < sizeof(strong_types) / sizeof(strong_types[0]); kind++) {
        const gc_handle_chunk_t *chunk;

        for (chunk = gc->handles->first_of_kind[strong_types[kind]]; chunk; chunk = chunk->next_of_kind) {
            iron_u32 slot;

            for (slot = 0; slot < GC_HANDLE_CHUNK_SLOTS; slot++) {
                if (chunk->slots[slot].target) {
                    iron_gc_mark(gc, chunk->slots[slot].target);
                }
            }
        }
    }
}

void iron_gc_handles_clear_unmarked(iron_gc_t *gc, iron_gc_handle_type_t type)
{
    gc_handle_chunk_t *chunk;

    if (!gc->handles) {
        return;
    }
    for (chunk = gc->handles->first_of_kind[type]; chunk; chunk = chunk->next_of_kind) {
        iron_u32 slot;

        for (slot = 0; slot < GC_HANDLE_CHUNK_SLOTS; slot++) {
            if (chunk->slots[slot].target && iron_gc_object_is_unmarked(gc, chunk->slots[slot].target)) {
                chunk->slots[slot].target = NULL;
            }
        }
    }
}

void iron_gc_handles_destroy(iron_gc_t *gc)
{
    struct iron_gc_handle_table *table = gc->handles;
    iron_u32 index;

    if (!table) {
        return;
    }
    for (index = 0; index < table->chunk_count; index++) {
        iron_free(gc->allocator, table->chunks[index], sizeof(*table->chunks[index]));
    }
    if (table->chunks) {
        iron_free(gc->allocator, table->chunks, table->chunk_capacity * sizeof(*table->chunks));
    }
    iron_free(gc->allocator, table, sizeof(*table));
    gc->handles = NULL;
}
