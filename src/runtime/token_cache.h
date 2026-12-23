/*
 * IronNet CLR Interpreter
 * token_cache.h - Resolution caches of the interpreter (runtime-internal)
 *
 * An open-addressing table from a key to a resolved runtime object, kept at most half full. Two kinds of owner use it:
 * - a method caches the tokens of its body (kinds METHOD, FIELD, TYPE, STRING). A token always resolves to the same member
 *   within one method object: generic code is instantiated into its own method objects (iron_type_make_generic,
 *   iron_method_make_generic), so the generic context is part of the method;
 * - a type caches the implementation of each virtual or interface method called on its instances (kind DISPATCH,
 *   keyed by the address of the called method).
 * Accessed under the execution lock only.
 */

#ifndef IRON_TOKEN_CACHE_H
#define IRON_TOKEN_CACHE_H

#include "iron/runtime.h"

typedef enum iron_token_cache_kind {
    IRON_TOKEN_CACHE_METHOD   = 1,
    IRON_TOKEN_CACHE_FIELD    = 2,
    IRON_TOKEN_CACHE_TYPE     = 3,
    IRON_TOKEN_CACHE_DISPATCH = 4,
    IRON_TOKEN_CACHE_STRING   = 5     /* an ldstr token: the interned string, alive for the context's life */
} iron_token_cache_kind_t;

typedef struct iron_token_cache_entry {
    uintptr_t key;                   /* 0: empty slot */
    iron_u32 kind;
    void *value;
    iron_assembly_t *assembly;       /* the assembly of a resolved method */
} iron_token_cache_entry_t;

struct iron_token_cache {
    iron_u32 capacity;               /* a power of two */
    iron_u32 count;
    iron_token_cache_entry_t entries[];
};

/* First probe slot of key in a table of mask + 1 entries: the key folded to 32 bits, then Fibonacci hashing, which
 * also spreads the low bits that pointer alignment leaves zero. */
static inline iron_u32 iron_token_cache_slot(uintptr_t key, iron_u32 mask)
{
    iron_u32 folded = (iron_u32)key ^ (iron_u32)((key >> 16) >> 16);

    return ((folded * 2654435761u) >> 7) & mask;
}

/* The entry for (key, kind) in cache, or NULL when there is none. */
static inline const iron_token_cache_entry_t *iron_token_cache_find(const iron_token_cache_t *cache, uintptr_t key, iron_u32 kind)
{
    iron_u32 mask;
    iron_u32 slot;

    if (!cache) {
        return NULL;
    }
    mask = cache->capacity - 1;
    for (slot = iron_token_cache_slot(key, mask); cache->entries[slot].key != 0; slot = (slot + 1) & mask) {
        if (cache->entries[slot].key == key && cache->entries[slot].kind == kind) {
            return &cache->entries[slot];
        }
    }
    return NULL;
}

/* Records (key, kind) -> value in *cache, creating or growing it; a failed allocation only leaves the key uncached. */
void iron_token_cache_store(iron_token_cache_t **cache, uintptr_t key, iron_u32 kind, void *value, iron_assembly_t *assembly);

/* Frees *cache and sets it to NULL (when its owner is freed). */
void iron_token_cache_release(iron_token_cache_t **cache);

#endif /* IRON_TOKEN_CACHE_H */
