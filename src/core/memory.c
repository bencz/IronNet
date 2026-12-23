/*
 * IronNet CLR Interpreter
 * memory.c - Memory management implementation
 */

#include "iron/memory.h"
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>

/* ============================================================================
 * Memory Utilities
 * ============================================================================ */

void iron_memcpy(void *dst, const void *src, iron_size size)
{
    memcpy(dst, src, size);
}

void iron_memmove(void *dst, const void *src, iron_size size)
{
    memmove(dst, src, size);
}

void iron_memset(void *dst, int val, iron_size size)
{
    memset(dst, val, size);
}

int iron_memcmp(const void *a, const void *b, iron_size size)
{
    return memcmp(a, b, size);
}

iron_size iron_strlen(const char *str)
{
    return strlen(str);
}

int iron_strcmp(const char *a, const char *b)
{
    return strcmp(a, b);
}

int iron_strncmp(const char *a, const char *b, iron_size n)
{
    return strncmp(a, b, n);
}

char *iron_strcpy(char *dst, const char *src)
{
    char *cursor;

    cursor = dst;
    while (*src != '\0') {
        *cursor = *src;
        cursor++;
        src++;
    }

    *cursor = '\0';
    return dst;
}

char *iron_strncpy(char *dst, const char *src, iron_size n)
{
    iron_size index;

    index = 0;
    while (index < n && src[index] != '\0') {
        dst[index] = src[index];
        index++;
    }

    while (index < n) {
        dst[index] = '\0';
        index++;
    }

    return dst;
}

/* ============================================================================
 * System Allocator
 * ============================================================================ */

static void *sys_alloc(iron_allocator_t *self, iron_size size, iron_size align)
{
    void *ptr;
    (void)self;
    (void)align;
    
    ptr = malloc(size);
    if (ptr) {
        iron_memset(ptr, 0, size);
    }
    return ptr;
}

static void *sys_realloc(iron_allocator_t *self, void *ptr, iron_size old_size,
                         iron_size new_size, iron_size align)
{
    void *new_ptr;
    (void)self;
    (void)old_size;
    (void)align;
    
    new_ptr = realloc(ptr, new_size);
    if (new_ptr && new_size > old_size) {
        iron_memset((char*)new_ptr + old_size, 0, new_size - old_size);
    }
    return new_ptr;
}

static void sys_free(iron_allocator_t *self, void *ptr, iron_size size)
{
    (void)self;
    (void)size;
    free(ptr);
}

static void sys_reset(iron_allocator_t *self)
{
    (void)self;
    /* System allocator doesn't support reset */
}

static void sys_destroy(iron_allocator_t *self)
{
    (void)self;
    /* System allocator is a singleton, nothing to destroy */
}

static const iron_allocator_vtable_t g_sys_allocator_vt = {
    sys_alloc,
    sys_realloc,
    sys_free,
    sys_reset,
    sys_destroy
};

static iron_allocator_t g_sys_allocator = {
    &g_sys_allocator_vt
};

iron_allocator_t *iron_system_allocator(void)
{
    return &g_sys_allocator;
}

/* ============================================================================
 * Arena Allocator
 * ============================================================================ */

#define ARENA_DEFAULT_BLOCK_SIZE (64 * 1024)
#define ARENA_ALIGNMENT 16

static iron_size align_up(iron_size size, iron_size align)
{
    return (size + align - 1) & ~(align - 1);
}

/* Block data starts ARENA_HEADER_SIZE bytes into the block, so a fresh block keeps the backing allocator's alignment. */
#define ARENA_HEADER_SIZE align_up(sizeof(iron_arena_block_t), ARENA_ALIGNMENT)

static iron_arena_block_t *arena_new_block(iron_arena_t *arena, iron_size min_size)
{
    iron_size data_size;
    iron_arena_block_t *block;

    if (min_size > SIZE_MAX - ARENA_HEADER_SIZE) {
        return NULL;
    }
    data_size = arena->block_size > ARENA_HEADER_SIZE ? arena->block_size - ARENA_HEADER_SIZE : 0;
    if (data_size < min_size) {
        data_size = min_size;
    }

    block = (iron_arena_block_t *)iron_alloc(arena->backing, data_size + ARENA_HEADER_SIZE);
    if (!block) return NULL;

    block->next = NULL;
    block->size = data_size;
    block->used = 0;
    arena->total_allocated += data_size + ARENA_HEADER_SIZE;
    return block;
}

static void arena_free_block(iron_arena_t *arena, iron_arena_block_t *block)
{
    arena->total_allocated -= block->size + ARENA_HEADER_SIZE;
    iron_free(arena->backing, block, block->size + ARENA_HEADER_SIZE);
}

/* size bytes aligned to align (a power of two) from the free end of block, or NULL when they do not fit. */
static void *arena_block_take(iron_arena_block_t *block, iron_size size, iron_size align)
{
    uintptr_t base;
    uintptr_t start;
    iron_size offset;

    base = (uintptr_t)block + ARENA_HEADER_SIZE;
    start = base + block->used;
    offset = (iron_size)(((start + (align - 1)) & ~(uintptr_t)(align - 1)) - base);
    if (offset > block->size || size > block->size - offset) {
        return NULL;
    }
    block->used = offset + size;
    return (void *)(base + offset);
}

static void *arena_alloc(iron_allocator_t *self, iron_size size, iron_size align)
{
    iron_arena_t *arena = (iron_arena_t *)self;
    iron_arena_block_t *block;
    iron_arena_block_t *next;
    iron_size needed;
    void *ptr;

    if (size == 0 || (align & (align - 1)) != 0) return NULL;
    if (align < ARENA_ALIGNMENT) align = ARENA_ALIGNMENT;
    if (size > SIZE_MAX - align) return NULL;

    block = arena->current;
    if (block) {
        ptr = arena_block_take(block, size, align);
        if (ptr) {
            return ptr;
        }
    }

    /* Blocks after the current one hold nothing (iron_arena_restore moved back before them): reuse the next one when
     * it is large enough, otherwise free it and put a block of the needed size in its place, so a run of growing
     * requests does not pile up blocks that are never used again. */
    /* The backing allocator may align blocks less than align (8 bytes on some 32-bit C libraries): leave room to
     * align the start. */
    needed = size + (align - 1);
    next = block ? block->next : arena->head;
    if (next && next->size >= needed) {
        next->used = 0;
        block = next;
    } else {
        iron_arena_block_t *new_block = arena_new_block(arena, needed);

        if (!new_block) return NULL;
        if (next) {
            new_block->next = next->next;
            arena_free_block(arena, next);
        }
        if (block) {
            block->next = new_block;
        } else {
            arena->head = new_block;
        }
        block = new_block;
    }
    arena->current = block;
    return arena_block_take(block, size, align);
}

static void *arena_realloc(iron_allocator_t *self, void *ptr, iron_size old_size,
                           iron_size new_size, iron_size align)
{
    void *new_ptr;
    
    if (!ptr) return arena_alloc(self, new_size, align);
    if (new_size == 0) return NULL;
    
    /* Arena doesn't support true realloc, just allocate new and copy */
    new_ptr = arena_alloc(self, new_size, align);
    if (new_ptr && old_size > 0) {
        iron_memcpy(new_ptr, ptr, old_size < new_size ? old_size : new_size);
    }
    return new_ptr;
}

static void arena_free(iron_allocator_t *self, void *ptr, iron_size size)
{
    /* Arena doesn't support individual frees */
    (void)self;
    (void)ptr;
    (void)size;
}

static void arena_reset(iron_allocator_t *self)
{
    iron_arena_t *arena = (iron_arena_t *)self;
    
    if (arena->head) {
        arena->head->used = 0;
    }
    arena->current = arena->head;
}

static void arena_destroy(iron_allocator_t *self)
{
    iron_arena_t *arena = (iron_arena_t *)self;
    iron_arena_block_t *block, *next;
    
    for (block = arena->head; block; block = next) {
        next = block->next;
        iron_free(arena->backing, block, block->size + ARENA_HEADER_SIZE);
    }
    
    arena->head = NULL;
    arena->current = NULL;
    arena->total_allocated = 0;
}

static const iron_allocator_vtable_t g_arena_vt = {
    arena_alloc,
    arena_realloc,
    arena_free,
    arena_reset,
    arena_destroy
};

void iron_arena_init(iron_arena_t *arena, iron_allocator_t *backing, 
                     iron_size block_size)
{
    arena->base.vt = &g_arena_vt;
    arena->head = NULL;
    arena->current = NULL;
    arena->backing = backing ? backing : iron_system_allocator();
    arena->block_size = block_size > 0 ? block_size : ARENA_DEFAULT_BLOCK_SIZE;
    arena->total_allocated = 0;
}

iron_arena_t *iron_arena_create(iron_allocator_t *backing, iron_size block_size)
{
    iron_arena_t *arena;
    iron_allocator_t *alloc = backing ? backing : iron_system_allocator();
    
    arena = (iron_arena_t *)iron_alloc(alloc, sizeof(iron_arena_t));
    if (!arena) return NULL;
    
    iron_arena_init(arena, backing, block_size);
    return arena;
}

iron_arena_mark_t iron_arena_save(iron_arena_t *arena)
{
    iron_arena_mark_t mark;
    mark.block = arena->current;
    mark.used = arena->current ? arena->current->used : 0;
    return mark;
}

/* O(1): the blocks after the mark are not touched; arena_alloc empties a block when it moves into it. */
void iron_arena_restore(iron_arena_t *arena, iron_arena_mark_t mark)
{
    if (mark.block) {
        mark.block->used = mark.used;
        arena->current = mark.block;
    } else {
        if (arena->head) {
            arena->head->used = 0;
        }
        arena->current = arena->head;
    }
}

/* ============================================================================
 * Pool Allocator
 * ============================================================================ */

#define POOL_DEFAULT_OBJECTS_PER_BLOCK 64

static void pool_add_block(iron_pool_t *pool)
{
    iron_size block_size;
    char *block, *obj;
    iron_size i;
    
    block_size = pool->object_size * pool->objects_per_block;
    block = (char *)iron_alloc(pool->backing, block_size);
    if (!block) return;
    
    /* Add block to list */
    if (pool->block_count >= pool->block_capacity) {
        iron_size new_cap = pool->block_capacity ? pool->block_capacity * 2 : 8;
        void **new_blocks = (void **)iron_realloc(pool->backing, pool->blocks,
            pool->block_capacity * sizeof(void*), new_cap * sizeof(void*));
        if (!new_blocks) {
            iron_free(pool->backing, block, block_size);
            return;
        }
        pool->blocks = new_blocks;
        pool->block_capacity = new_cap;
    }
    pool->blocks[pool->block_count++] = block;
    
    /* Add objects to free list */
    for (i = 0; i < pool->objects_per_block; i++) {
        obj = block + i * pool->object_size;
        *(void **)obj = pool->free_list;
        pool->free_list = obj;
    }
    
    pool->total_allocated += pool->objects_per_block;
    pool->total_free += pool->objects_per_block;
}

static void *pool_alloc(iron_allocator_t *self, iron_size size, iron_size align)
{
    iron_pool_t *pool = (iron_pool_t *)self;
    void *obj;
    
    (void)size;
    (void)align;
    
    if (!pool->free_list) {
        pool_add_block(pool);
        if (!pool->free_list) return NULL;
    }
    
    obj = pool->free_list;
    pool->free_list = *(void **)obj;
    pool->total_free--;
    
    iron_memset(obj, 0, pool->object_size);
    return obj;
}

static void *pool_realloc(iron_allocator_t *self, void *ptr, iron_size old_size,
                          iron_size new_size, iron_size align)
{
    /* Pool doesn't support realloc */
    (void)self;
    (void)ptr;
    (void)old_size;
    (void)new_size;
    (void)align;
    return NULL;
}

static void pool_free_obj(iron_allocator_t *self, void *ptr, iron_size size)
{
    iron_pool_t *pool = (iron_pool_t *)self;
    
    (void)size;
    
    if (!ptr) return;
    
    *(void **)ptr = pool->free_list;
    pool->free_list = ptr;
    pool->total_free++;
}

static void pool_reset(iron_allocator_t *self)
{
    iron_pool_t *pool = (iron_pool_t *)self;
    iron_size i, j;
    char *block, *obj;
    
    pool->free_list = NULL;
    pool->total_free = 0;
    
    for (i = 0; i < pool->block_count; i++) {
        block = (char *)pool->blocks[i];
        for (j = 0; j < pool->objects_per_block; j++) {
            obj = block + j * pool->object_size;
            *(void **)obj = pool->free_list;
            pool->free_list = obj;
        }
        pool->total_free += pool->objects_per_block;
    }
}

static void pool_destroy(iron_allocator_t *self)
{
    iron_pool_t *pool = (iron_pool_t *)self;
    iron_size i;
    iron_size block_size = pool->object_size * pool->objects_per_block;
    
    for (i = 0; i < pool->block_count; i++) {
        iron_free(pool->backing, pool->blocks[i], block_size);
    }
    
    if (pool->blocks) {
        iron_free(pool->backing, pool->blocks, 
                  pool->block_capacity * sizeof(void*));
    }
    
    pool->blocks = NULL;
    pool->block_count = 0;
    pool->block_capacity = 0;
    pool->free_list = NULL;
    pool->total_allocated = 0;
    pool->total_free = 0;
}

static const iron_allocator_vtable_t g_pool_vt = {
    pool_alloc,
    pool_realloc,
    pool_free_obj,
    pool_reset,
    pool_destroy
};

void iron_pool_init(iron_pool_t *pool, iron_allocator_t *backing,
                    iron_size object_size, iron_size objects_per_block)
{
    /* Ensure minimum object size for free list pointer */
    if (object_size < sizeof(void*)) {
        object_size = sizeof(void*);
    }
    /* Align object size */
    object_size = align_up(object_size, sizeof(void*));
    
    pool->base.vt = &g_pool_vt;
    pool->backing = backing ? backing : iron_system_allocator();
    pool->free_list = NULL;
    pool->object_size = object_size;
    pool->objects_per_block = objects_per_block > 0 ? 
                              objects_per_block : POOL_DEFAULT_OBJECTS_PER_BLOCK;
    pool->total_allocated = 0;
    pool->total_free = 0;
    pool->blocks = NULL;
    pool->block_count = 0;
    pool->block_capacity = 0;
}

iron_pool_t *iron_pool_create(iron_allocator_t *backing,
                              iron_size object_size, iron_size objects_per_block)
{
    iron_pool_t *pool;
    iron_allocator_t *alloc = backing ? backing : iron_system_allocator();
    
    pool = (iron_pool_t *)iron_alloc(alloc, sizeof(iron_pool_t));
    if (!pool) return NULL;
    
    iron_pool_init(pool, backing, object_size, objects_per_block);
    return pool;
}

/* ============================================================================
 * Dynamic Array
 * ============================================================================ */

void *iron_array_create_(iron_allocator_t *alloc, iron_size elem_size, 
                         iron_size capacity)
{
    iron_array_header_t *header;
    iron_size total_size;
    
    if (!alloc) alloc = iron_system_allocator();
    if (capacity == 0) capacity = 8;
    
    total_size = sizeof(iron_array_header_t) + elem_size * capacity;
    header = (iron_array_header_t *)iron_alloc(alloc, total_size);
    if (!header) return NULL;
    
    header->allocator = alloc;
    header->length = 0;
    header->capacity = capacity;
    
    return header + 1;
}

void *iron_array_grow_(void *array, iron_size elem_size, iron_size min_capacity)
{
    iron_array_header_t *header;
    iron_size new_capacity, old_size, new_size;
    iron_array_header_t *new_header;
    
    if (!array) {
        return iron_array_create_(NULL, elem_size, min_capacity);
    }
    
    header = IRON_ARRAY_HEADER(array);
    
    if (min_capacity <= header->capacity) {
        return array;
    }
    
    new_capacity = header->capacity * 2;
    if (new_capacity < min_capacity) {
        new_capacity = min_capacity;
    }
    
    old_size = sizeof(iron_array_header_t) + elem_size * header->capacity;
    new_size = sizeof(iron_array_header_t) + elem_size * new_capacity;
    
    new_header = (iron_array_header_t *)iron_realloc(header->allocator, 
                                                      header, old_size, new_size);
    if (!new_header) return NULL;
    
    new_header->capacity = new_capacity;
    return new_header + 1;
}

void iron_array_free_(void *array, iron_size elem_size)
{
    iron_array_header_t *header;
    iron_size total_size;
    
    if (!array) return;
    
    header = IRON_ARRAY_HEADER(array);
    total_size = sizeof(iron_array_header_t) + elem_size * header->capacity;
    iron_free(header->allocator, header, total_size);
}

/* ============================================================================
 * String Builder
 * ============================================================================ */

void iron_sb_init(iron_string_builder_t *sb, iron_allocator_t *alloc,
                  iron_size initial_capacity)
{
    sb->allocator = alloc ? alloc : iron_system_allocator();
    sb->length = 0;
    sb->failed = IRON_FALSE;
    sb->owns_data = IRON_TRUE;
    sb->capacity = initial_capacity > 0 ? initial_capacity : 64;
    sb->data = (char *)iron_alloc(sb->allocator, sb->capacity);
    if (sb->data) {
        sb->data[0] = '\0';
    } else {
        sb->capacity = 0;
        sb->failed = IRON_TRUE;
    }
}

void iron_sb_init_buffer(iron_string_builder_t *sb, iron_allocator_t *alloc, char *buffer, iron_size size)
{
    sb->allocator = alloc ? alloc : iron_system_allocator();
    sb->length = 0;
    sb->failed = size == 0;
    sb->owns_data = IRON_FALSE;
    sb->data = size != 0 ? buffer : NULL;
    sb->capacity = size;
    if (sb->data) {
        sb->data[0] = '\0';
    }
}

void iron_sb_destroy(iron_string_builder_t *sb)
{
    if (sb->data && sb->owns_data) {
        iron_free(sb->allocator, sb->data, sb->capacity);
        sb->data = NULL;
    }
    sb->length = 0;
    sb->capacity = 0;
}

void iron_sb_clear(iron_string_builder_t *sb)
{
    sb->length = 0;
    if (sb->data) {
        sb->data[0] = '\0';
    }
}

void iron_sb_reserve(iron_string_builder_t *sb, iron_size capacity)
{
    char *new_data;
    
    if (capacity <= sb->capacity) return;
    
    if (!sb->owns_data) {
        new_data = (char *)iron_alloc(sb->allocator, capacity);
        if (new_data && sb->data) {
            iron_memcpy(new_data, sb->data, sb->length + 1);
        }
        if (new_data) {
            sb->owns_data = IRON_TRUE;
        }
    } else {
        new_data = (char *)iron_realloc(sb->allocator, sb->data, sb->capacity, capacity);
    }
    if (new_data) {
        sb->data = new_data;
        sb->capacity = capacity;
    } else {
        sb->failed = IRON_TRUE;
    }
}

/* Makes room for len more characters and the terminator; IRON_FALSE, with failed set, when that is impossible. */
static iron_bool sb_make_room(iron_string_builder_t *sb, iron_size len)
{
    iron_size needed;
    iron_size new_capacity;

    if (sb->failed || !iron_size_mul_add(1, sb->length, len, &needed) || !iron_size_mul_add(1, needed, 1, &needed)) {
        sb->failed = IRON_TRUE;
        return IRON_FALSE;
    }
    if (needed <= sb->capacity) {
        return IRON_TRUE;
    }
    new_capacity = sb->capacity <= SIZE_MAX / 2 ? sb->capacity * 2 : SIZE_MAX;
    if (new_capacity < needed) {
        new_capacity = needed;
    }
    iron_sb_reserve(sb, new_capacity);
    return !sb->failed;
}

void iron_sb_append(iron_string_builder_t *sb, const char *str, iron_size len)
{
    if (!str || len == 0 || !sb_make_room(sb, len)) return;
    
    iron_memcpy(sb->data + sb->length, str, len);
    sb->length += len;
    sb->data[sb->length] = '\0';
}

void iron_sb_append_cstr(iron_string_builder_t *sb, const char *str)
{
    if (str) {
        iron_sb_append(sb, str, iron_strlen(str));
    }
}

void iron_sb_append_char(iron_string_builder_t *sb, char c)
{
    iron_sb_append(sb, &c, 1);
}

void iron_sb_printf(iron_string_builder_t *sb, const char *fmt, ...)
{
    va_list args;
    va_list measure;
    int len;

    va_start(args, fmt);
    va_copy(measure, args);
    len = vsnprintf(NULL, 0, fmt, measure);
    va_end(measure);
    if (len < 0) {
        sb->failed = IRON_TRUE;
    } else if (len > 0 && sb_make_room(sb, (iron_size)len)) {
        (void)vsnprintf(sb->data + sb->length, sb->capacity - sb->length, fmt, args);
        sb->length += (iron_size)len;
    }
    va_end(args);
}

iron_string_view_t iron_sb_view(const iron_string_builder_t *sb)
{
    iron_string_view_t sv;
    sv.data = sb->data;
    sv.length = sb->length;
    return sv;
}

iron_bool iron_sb_failed(const iron_string_builder_t *sb)
{
    return sb->failed;
}

char *iron_sb_to_cstr(iron_string_builder_t *sb, iron_allocator_t *alloc)
{
    char *str;
    
    if (sb->failed || !sb->data) {
        return NULL;
    }
    if (!alloc) alloc = sb->allocator;
    
    str = (char *)iron_alloc(alloc, sb->length + 1);
    if (str) {
        iron_memcpy(str, sb->data, sb->length + 1);
    }
    return str;
}

/* ============================================================================
 * Hash Map
 * ============================================================================ */

#define HASHMAP_INITIAL_CAPACITY 16u

/* FNV-1a over size bytes. Not keyed: maps whose keys an attacker chooses need a seeded hash. */
iron_u32 iron_hash_bytes(const void *data, iron_size size)
{
    const iron_u8 *bytes = (const iron_u8 *)data;
    iron_u32 hash = 2166136261u;
    iron_size i;

    for (i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }

    return hash;
}

iron_u32 iron_hash_string(const void *key, iron_size key_size)
{
    const char *str = *(const char **)key;
    (void)key_size;
    return iron_hash_bytes(str, iron_strlen(str));
}

/* Pointers are aligned, so their low bits carry no information; a multiplicative mix spreads the rest. */
iron_u32 iron_hash_ptr(const void *key, iron_size key_size)
{
    const void *value;

    (void)key_size;
    memcpy(&value, key, sizeof(value));
    return iron_pointer_hash(value);
}

iron_u32 iron_hash_u32(const void *key, iron_size key_size)
{
    iron_u32 value;

    (void)key_size;
    memcpy(&value, key, sizeof(value));
    return value * 2654435761u;
}

iron_bool iron_string_eq(const void *a, const void *b, iron_size key_size)
{
    const char *sa = *(const char **)a;
    const char *sb = *(const char **)b;
    (void)key_size;
    return iron_strcmp(sa, sb) == 0;
}

iron_bool iron_ptr_eq(const void *a, const void *b, iron_size key_size)
{
    (void)key_size;
    return *(void **)a == *(void **)b;
}

void iron_hashmap_init(iron_hashmap_t *map, iron_allocator_t *alloc,
                       iron_size key_size, iron_size value_size,
                       iron_hash_fn hash_fn, iron_key_eq_fn key_eq_fn)
{
    memset(map, 0, sizeof(*map));
    map->allocator = alloc ? alloc : iron_system_allocator();
    map->key_size = key_size;
    map->value_size = value_size;
    map->hash_fn = hash_fn ? hash_fn : iron_hash_bytes;
    map->key_eq_fn = key_eq_fn;
}

/* The strictest alignment of the scalar types a key or value can hold. */
typedef union hashmap_widest {
    long double floating;
    long long integer;
    void *pointer;
    void (*function)(void);
} hashmap_widest_t;

/* Offsets of the keys and the values in the storage of a map with capacity slots, each part aligned for any scalar. */
static iron_bool hashmap_layout(const iron_hashmap_t *map, iron_size capacity, iron_size *keys_offset, iron_size *values_offset, iron_size *total)
{
    const iron_size align = _Alignof(hashmap_widest_t);
    iron_size hashes_bytes;
    iron_size keys_bytes;
    iron_size values_bytes;

    if (!iron_size_mul_add(capacity, sizeof(iron_u32), align - 1, &hashes_bytes) ||
        !iron_size_mul_add(capacity, map->key_size, align - 1, &keys_bytes) ||
        !iron_size_mul_add(capacity, map->value_size, 0, &values_bytes)) {
        return IRON_FALSE;
    }
    *keys_offset = hashes_bytes / align * align;
    *values_offset = *keys_offset + keys_bytes / align * align;
    if (*values_offset < *keys_offset || values_bytes > SIZE_MAX - *values_offset) {
        return IRON_FALSE;
    }
    *total = *values_offset + values_bytes;
    return IRON_TRUE;
}

static iron_bool hashmap_storage_size(const iron_hashmap_t *map, iron_size *total)
{
    iron_size keys_offset;
    iron_size values_offset;

    return hashmap_layout(map, map->capacity, &keys_offset, &values_offset, total);
}

/* The first capacity of a pointer set; it doubles when half full. */
#define POINTER_SET_FIRST_CAPACITY 16u

void iron_pointer_set_init(iron_pointer_set_t *set, iron_allocator_t *allocator)
{
    memset(set, 0, sizeof(*set));
    set->allocator = allocator;
}

void iron_pointer_set_destroy(iron_pointer_set_t *set)
{
    if (set->slots) {
        iron_free(set->allocator, (void *)set->slots, set->capacity * sizeof(*set->slots));
    }
    iron_pointer_set_init(set, set->allocator);
}

/* Moves every member to a new array of capacity slots. */
static iron_bool pointer_set_resize(iron_pointer_set_t *set, iron_size capacity)
{
    const void **slots;
    iron_size bytes;
    iron_size index;

    if (!iron_size_mul_add(capacity, sizeof(*slots), 0, &bytes) || !(slots = (const void **)iron_alloc(set->allocator, bytes))) {
        return IRON_FALSE;
    }
    memset((void *)slots, 0, bytes);
    for (index = 0; index < set->capacity; index++) {
        const void *member = set->slots[index];
        iron_size slot;

        if (!member) {
            continue;
        }
        for (slot = iron_pointer_hash(member) & (capacity - 1); slots[slot]; slot = (slot + 1) & (capacity - 1)) {
        }
        slots[slot] = member;
    }
    if (set->slots) {
        iron_free(set->allocator, (void *)set->slots, set->capacity * sizeof(*set->slots));
    }
    set->slots = slots;
    set->capacity = capacity;
    return IRON_TRUE;
}

iron_bool iron_pointer_set_add(iron_pointer_set_t *set, const void *pointer)
{
    iron_size index;

    if (!pointer) {
        return IRON_FALSE;
    }
    /* Growing first keeps one probe loop; a member already present only makes the growth happen one add early. */
    if ((set->count + 1) * 2 > set->capacity) {
        iron_size capacity = set->capacity != 0 ? set->capacity * 2 : POINTER_SET_FIRST_CAPACITY;

        if (capacity <= set->capacity || !pointer_set_resize(set, capacity)) {
            return IRON_FALSE;
        }
    }
    for (index = iron_pointer_hash(pointer) & (set->capacity - 1); set->slots[index]; index = (index + 1) & (set->capacity - 1)) {
        if (set->slots[index] == pointer) {
            return IRON_TRUE;
        }
    }
    set->slots[index] = pointer;
    set->count++;
    return IRON_TRUE;
}

void iron_pointer_set_remove(iron_pointer_set_t *set, const void *pointer)
{
    iron_size mask;
    iron_size hole;
    iron_size index;

    if (set->count == 0 || !pointer) {
        return;
    }
    mask = set->capacity - 1;
    for (hole = iron_pointer_hash(pointer) & mask; set->slots[hole] != pointer; hole = (hole + 1) & mask) {
        if (!set->slots[hole]) {
            return;
        }
    }
    set->slots[hole] = NULL;
    set->count--;
    /* A later member of the run moves into the hole unless its home slot lies cyclically in (hole, index]: there it is
     * still reachable from its home. */
    for (index = (hole + 1) & mask; set->slots[index]; index = (index + 1) & mask) {
        iron_size home = iron_pointer_hash(set->slots[index]) & mask;

        if (((index - home) & mask) >= ((index - hole) & mask)) {
            set->slots[hole] = set->slots[index];
            set->slots[index] = NULL;
            hole = index;
        }
    }
}

void iron_hashmap_destroy(iron_hashmap_t *map)
{
    iron_size total;

    if (map->storage && hashmap_storage_size(map, &total)) {
        iron_free(map->allocator, map->storage, total);
    }
    map->storage = NULL;
    map->hashes = NULL;
    map->keys = NULL;
    map->values = NULL;
    map->capacity = 0;
    map->count = 0;
}

static iron_u32 hashmap_hash(const iron_hashmap_t *map, const void *key)
{
    iron_u32 hash = map->hash_fn(key, map->key_size);

    return hash != 0 ? hash : 1u;
}

static iron_bool hashmap_keys_equal(const iron_hashmap_t *map, iron_size slot, const void *key)
{
    const void *stored = map->keys + slot * map->key_size;

    return map->key_eq_fn ? map->key_eq_fn(stored, key, map->key_size) : iron_memcmp(stored, key, map->key_size) == 0;
}

/* The slot holding key, or the empty slot where it would go. */
static iron_size hashmap_probe(const iron_hashmap_t *map, const void *key, iron_u32 hash)
{
    iron_size mask = map->capacity - 1;
    iron_size slot = hash & mask;

    while (map->hashes[slot] != 0) {
        if (map->hashes[slot] == hash && hashmap_keys_equal(map, slot, key)) {
            break;
        }
        slot = (slot + 1) & mask;
    }
    return slot;
}

static iron_bool hashmap_resize(iron_hashmap_t *map, iron_size new_capacity)
{
    iron_hashmap_t grown;
    iron_size keys_offset;
    iron_size values_offset;
    iron_size total;
    iron_size slot;

    grown = *map;
    if (!hashmap_layout(map, new_capacity, &keys_offset, &values_offset, &total)) {
        return IRON_FALSE;
    }
    grown.storage = (iron_u8 *)iron_alloc(map->allocator, total);
    if (!grown.storage) {
        return IRON_FALSE;
    }
    iron_memset(grown.storage, 0, total);
    grown.hashes = (iron_u32 *)grown.storage;
    grown.keys = grown.storage + keys_offset;
    grown.values = grown.storage + values_offset;
    grown.capacity = new_capacity;
    grown.count = 0;

    for (slot = 0; slot < map->capacity; slot++) {
        if (map->hashes[slot] != 0) {
            iron_size target = hashmap_probe(&grown, map->keys + slot * map->key_size, map->hashes[slot]);

            grown.hashes[target] = map->hashes[slot];
            iron_memcpy(grown.keys + target * map->key_size, map->keys + slot * map->key_size, map->key_size);
            iron_memcpy(grown.values + target * map->value_size, map->values + slot * map->value_size, map->value_size);
            grown.count++;
        }
    }

    iron_hashmap_destroy(map);
    *map = grown;
    return IRON_TRUE;
}

iron_bool iron_hashmap_get(const iron_hashmap_t *map, const void *key, void *value_out)
{
    iron_u32 hash;
    iron_size slot;

    if (map->capacity == 0) {
        return IRON_FALSE;
    }
    hash = hashmap_hash(map, key);
    slot = hashmap_probe(map, key, hash);
    if (map->hashes[slot] == 0) {
        return IRON_FALSE;
    }
    if (value_out) {
        iron_memcpy(value_out, map->values + slot * map->value_size, map->value_size);
    }
    return IRON_TRUE;
}

iron_bool iron_hashmap_set(iron_hashmap_t *map, const void *key, const void *value)
{
    iron_u32 hash;
    iron_size slot;

    if (!map || !key || !value || !map->allocator || map->key_size == 0 || map->value_size == 0) {
        return IRON_FALSE;
    }

    if (map->capacity == 0) {
        if (!hashmap_resize(map, HASHMAP_INITIAL_CAPACITY)) {
            return IRON_FALSE;
        }
    } else if ((map->count + 1) * 4 > map->capacity * 3) {
        if (map->capacity > SIZE_MAX / 2 || !hashmap_resize(map, map->capacity * 2)) {
            return IRON_FALSE;
        }
    }

    hash = hashmap_hash(map, key);
    slot = hashmap_probe(map, key, hash);
    if (map->hashes[slot] == 0) {
        map->hashes[slot] = hash;
        iron_memcpy(map->keys + slot * map->key_size, key, map->key_size);
        map->count++;
    }
    iron_memcpy(map->values + slot * map->value_size, value, map->value_size);
    return IRON_TRUE;
}

iron_bool iron_hashmap_remove(iron_hashmap_t *map, const void *key)
{
    iron_size mask;
    iron_size slot;
    iron_size next;

    if (map->capacity == 0) {
        return IRON_FALSE;
    }
    slot = hashmap_probe(map, key, hashmap_hash(map, key));
    if (map->hashes[slot] == 0) {
        return IRON_FALSE;
    }

    /* Backward-shift deletion: each later entry of the probe run moves into the hole if its home slot allows it. */
    mask = map->capacity - 1;
    map->hashes[slot] = 0;
    map->count--;
    for (next = (slot + 1) & mask; map->hashes[next] != 0; next = (next + 1) & mask) {
        iron_size home = map->hashes[next] & mask;

        if (((next - home) & mask) >= ((next - slot) & mask)) {
            map->hashes[slot] = map->hashes[next];
            iron_memcpy(map->keys + slot * map->key_size, map->keys + next * map->key_size, map->key_size);
            iron_memcpy(map->values + slot * map->value_size, map->values + next * map->value_size, map->value_size);
            map->hashes[next] = 0;
            slot = next;
        }
    }
    return IRON_TRUE;
}

void iron_hashmap_clear(iron_hashmap_t *map)
{
    if (map->hashes) {
        iron_memset(map->hashes, 0, map->capacity * sizeof(iron_u32));
    }
    map->count = 0;
}

/* ============================================================================
 * String Interner
 * ============================================================================ */

void iron_interner_init(iron_interner_t *interner, iron_allocator_t *alloc)
{
    interner->allocator = alloc ? alloc : iron_system_allocator();
    iron_arena_init(&interner->string_arena, interner->allocator, 4096);
    iron_hashmap_init(&interner->map, interner->allocator,
                      sizeof(const char*), sizeof(const char*),
                      iron_hash_string, iron_string_eq);
}

void iron_interner_destroy(iron_interner_t *interner)
{
    iron_hashmap_destroy(&interner->map);
    iron_allocator_destroy(&interner->string_arena.base);
}

const char *iron_intern(iron_interner_t *interner, const char *str, iron_size len)
{
    const char *existing;
    char *interned;
    
    if (!str) return NULL;
    
    /* Check if already interned */
    if (iron_hashmap_get(&interner->map, &str, &existing)) {
        return existing;
    }
    
    /* Allocate and copy string */
    interned = (char *)iron_alloc(&interner->string_arena.base, len + 1);
    if (!interned) return NULL;
    
    iron_memcpy(interned, str, len);
    interned[len] = '\0';
    
    /* Add to map */
    if (!iron_hashmap_set(&interner->map, &interned, &interned)) {
        return NULL;
    }
    
    return interned;
}

const char *iron_intern_cstr(iron_interner_t *interner, const char *str)
{
    if (!str) return NULL;
    return iron_intern(interner, str, iron_strlen(str));
}
