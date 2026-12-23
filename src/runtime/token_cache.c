/*
 * IronNet CLR Interpreter
 * token_cache.c - Resolution caches of the interpreter
 */

#include "token_cache.h"
#include "iron/memory.h"
#include <string.h>

#define TOKEN_CACHE_INITIAL_CAPACITY 16u

static iron_size token_cache_bytes(iron_u32 capacity)
{
    return sizeof(iron_token_cache_t) + (iron_size)capacity * sizeof(iron_token_cache_entry_t);
}

static iron_token_cache_t *token_cache_create(iron_u32 capacity)
{
    iron_token_cache_t *cache = (iron_token_cache_t *)iron_alloc(iron_system_allocator(), token_cache_bytes(capacity));

    if (cache) {
        memset(cache, 0, token_cache_bytes(capacity));
        cache->capacity = capacity;
    }
    return cache;
}

static void token_cache_insert(iron_token_cache_t *cache, const iron_token_cache_entry_t *entry)
{
    iron_u32 mask = cache->capacity - 1;
    iron_u32 slot;

    for (slot = iron_token_cache_slot(entry->key, mask); cache->entries[slot].key != 0; slot = (slot + 1) & mask) {
        if (cache->entries[slot].key == entry->key && cache->entries[slot].kind == entry->kind) {
            cache->entries[slot] = *entry;
            return;
        }
    }
    cache->entries[slot] = *entry;
    cache->count++;
}

void iron_token_cache_store(iron_token_cache_t **cache_field, uintptr_t key, iron_u32 kind, void *value, iron_assembly_t *assembly)
{
    iron_token_cache_t *cache;
    iron_token_cache_entry_t entry;

    if (!cache_field || key == 0 || !value) {
        return;
    }

    cache = *cache_field;
    if (!cache) {
        cache = token_cache_create(TOKEN_CACHE_INITIAL_CAPACITY);
        if (!cache) {
            return;
        }
        *cache_field = cache;
    } else if ((cache->count + 1) * 2 > cache->capacity) {
        /* Kept at most half full, so probes stay short. */
        iron_token_cache_t *grown;
        iron_u32 index;

        if (cache->capacity > UINT32_MAX / 2) {
            return;
        }
        grown = token_cache_create(cache->capacity * 2);
        if (!grown) {
            return;
        }
        for (index = 0; index < cache->capacity; index++) {
            if (cache->entries[index].key != 0) {
                token_cache_insert(grown, &cache->entries[index]);
            }
        }
        iron_free(iron_system_allocator(), cache, token_cache_bytes(cache->capacity));
        cache = grown;
        *cache_field = cache;
    }

    entry.key = key;
    entry.kind = kind;
    entry.value = value;
    entry.assembly = assembly;
    token_cache_insert(cache, &entry);
}

void iron_token_cache_release(iron_token_cache_t **cache_field)
{
    if (cache_field && *cache_field) {
        iron_free(iron_system_allocator(), *cache_field, token_cache_bytes((*cache_field)->capacity));
        *cache_field = NULL;
    }
}
