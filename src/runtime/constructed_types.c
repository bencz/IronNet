/*
 * IronNet CLR Interpreter
 * constructed_types.c - Arrays, pointers and byrefs, and release of constructed types
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

void iron_constructed_type_free(iron_domain_t *domain, iron_runtime_type_t *type)
{
    iron_u32 index;

    if (!domain || !type) {
        return;
    }

    iron_domain_unregister_descriptor(domain, type);

    if (type->fields) {
        for (index = 0; index < type->field_count; index++) {
            if (type->fields[index]) {
                iron_free(domain->allocator, type->fields[index], sizeof(iron_runtime_field_t));
            }
        }
        iron_free(domain->allocator, type->fields, type->field_count * sizeof(iron_runtime_field_t *));
    }

    if (type->methods) {
        for (index = 0; index < type->method_count; index++) {
            if (type->methods[index]) {
                if (type->methods[index]->params) {
                    iron_params_free(domain->allocator, type->methods[index]->params, type->methods[index]->param_count);
                }
                if (type->methods[index]->locals) {
                    iron_free(domain->allocator,
                              type->methods[index]->locals,
                              (iron_size)type->methods[index]->local_count * sizeof(iron_runtime_type_t *));
                }
                if (type->methods[index]->generic_params) {
                    iron_generic_parameters_free(domain->allocator, type->methods[index]->generic_params, type->methods[index]->generic_param_count);
                }
                iron_token_cache_release(&type->methods[index]->token_cache);
                iron_free(domain->allocator, type->methods[index], sizeof(iron_runtime_method_t));
            }
        }
        iron_free(domain->allocator, type->methods, type->method_count * sizeof(iron_runtime_method_t *));
    }

    if (type->properties) {
        for (index = 0; index < type->property_count; index++) {
            if (type->properties[index]) {
                if (type->properties[index]->index_params) {
                    iron_params_free(domain->allocator, type->properties[index]->index_params, type->properties[index]->index_param_count);
                }
                iron_free(domain->allocator, type->properties[index], sizeof(iron_runtime_property_t));
            }
        }
        iron_free(domain->allocator, type->properties, type->property_count * sizeof(iron_runtime_property_t *));
    }

    if (type->events) {
        for (index = 0; index < type->event_count; index++) {
            if (type->events[index]) {
                iron_free(domain->allocator, type->events[index], sizeof(iron_runtime_event_t));
            }
        }
        iron_free(domain->allocator, type->events, type->event_count * sizeof(iron_runtime_event_t *));
    }

    if (type->nested_types) {
        iron_free(domain->allocator, type->nested_types, type->nested_type_count * sizeof(iron_runtime_type_t *));
    }

    if (type->interfaces) {
        iron_free(domain->allocator, type->interfaces, type->interface_count * sizeof(iron_runtime_type_t *));
    }
    iron_token_cache_release(&type->dispatch_cache);
    iron_type_free_method_table(domain->allocator, type);
    if (type->static_data) {
        iron_free(domain->allocator, type->static_data, type->static_data_size);
    }
    if (type->generic_args) {
        iron_free(domain->allocator, type->generic_args, type->generic_arg_count * sizeof(iron_runtime_type_t *));
    }
    if (type->generic_params) {
        iron_generic_parameters_free(domain->allocator, type->generic_params, type->generic_param_count);
    }

    iron_free(domain->allocator, type, sizeof(iron_runtime_type_t));
}

/* A constructed type is identified by its structure (II.8.2.2 in Partition I, II.23.2.12-14): the element or
 * generic definition it is built from, its generic arguments, and its shape (the element type of the construction
 * and, for a general array, its rank). Two constructions of the same structure are the same type. */
typedef struct iron_constructed_key {
    const iron_runtime_type_t *base;
    iron_runtime_type_t *const *args;
    iron_u32 arg_count;
    iron_u32 shape;
} iron_constructed_key_t;

#define IRON_CONSTRUCTED_SHAPE(element_type, rank) ((iron_u32)(element_type) | ((iron_u32)(rank) << 8))

static iron_u32 constructed_key_hash(const void *key, iron_size key_size)
{
    const iron_constructed_key_t *constructed = (const iron_constructed_key_t *)key;
    iron_u32 hash;
    iron_u32 index;

    (void)key_size;
    hash = iron_hash_ptr(&constructed->base, sizeof(constructed->base)) ^ (constructed->shape * 2654435761U);
    for (index = 0; index < constructed->arg_count; index++) {
        hash = hash * 16777619U ^ iron_hash_ptr(&constructed->args[index], sizeof(constructed->args[index]));
    }
    return hash;
}

static iron_bool constructed_key_equals(const void *left, const void *right, iron_size key_size)
{
    const iron_constructed_key_t *a = (const iron_constructed_key_t *)left;
    const iron_constructed_key_t *b = (const iron_constructed_key_t *)right;
    iron_u32 index;

    (void)key_size;
    if (a->base != b->base || a->shape != b->shape || a->arg_count != b->arg_count) {
        return IRON_FALSE;
    }
    for (index = 0; index < a->arg_count; index++) {
        if (a->args[index] != b->args[index]) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static iron_constructed_key_t constructed_key_of(const iron_runtime_type_t *type)
{
    iron_constructed_key_t key;

    if (type->is_generic_instance) {
        key.base = type->generic_definition;
        key.args = type->generic_args;
        key.arg_count = type->generic_arg_count;
        key.shape = IRON_CONSTRUCTED_SHAPE(IRON_TYPE_GENERICINST, 0);
    } else {
        key.base = type->element;
        key.args = NULL;
        key.arg_count = 0;
        key.shape = IRON_CONSTRUCTED_SHAPE(type->element_type, type->element_type == IRON_TYPE_ARRAY ? type->array_rank : 0);
    }
    return key;
}

void iron_constructed_types_init(iron_domain_t *domain)
{
    iron_hashmap_init(&domain->constructed_types, domain->allocator, sizeof(iron_constructed_key_t), sizeof(iron_runtime_type_t *),
                      constructed_key_hash, constructed_key_equals);
}

void iron_constructed_types_destroy(iron_domain_t *domain)
{
    iron_u32 slot;

    for (slot = 0; slot < domain->constructed_types.capacity; slot++) {
        const void *value = iron_hashmap_slot_value(&domain->constructed_types, slot);
        iron_runtime_type_t *type;

        if (value) {
            memcpy(&type, value, sizeof(type));
            iron_constructed_type_free(domain, type);
        }
    }
    iron_hashmap_destroy(&domain->constructed_types);
}

iron_runtime_type_t *iron_constructed_type_lookup(iron_domain_t *domain, const iron_runtime_type_t *base, iron_runtime_type_t *const *args, iron_u32 arg_count)
{
    iron_constructed_key_t key;
    iron_runtime_type_t *found;

    key.base = base;
    key.args = args;
    key.arg_count = arg_count;
    key.shape = IRON_CONSTRUCTED_SHAPE(IRON_TYPE_GENERICINST, 0);
    return iron_hashmap_get(&domain->constructed_types, &key, &found) ? found : NULL;
}

iron_bool iron_constructed_type_publish(iron_domain_t *domain, iron_runtime_type_t *type)
{
    iron_constructed_key_t key = constructed_key_of(type);

    if (!iron_hashmap_set(&domain->constructed_types, &key, &type)) {
        return IRON_FALSE;
    }
    if (!iron_domain_register_descriptor(domain, type)) {
        iron_hashmap_remove(&domain->constructed_types, &key);
        return IRON_FALSE;
    }
    return IRON_TRUE;
}

/* Arrays, pointers and byrefs are cached on their element, so a construction seen before needs no hashing; a general
 * array of rank r is looked up by (element, rank). */
static iron_runtime_type_t *make_element_type(iron_domain_t *domain, iron_runtime_type_t *element, iron_element_type_t element_type, iron_u32 rank)
{
    iron_runtime_type_t **cache;
    iron_runtime_type_t *type;
    iron_constructed_key_t key;

    cache = element_type == IRON_TYPE_SZARRAY ? &element->szarray_type :
            element_type == IRON_TYPE_PTR ? &element->pointer_type :
            element_type == IRON_TYPE_BYREF ? &element->byref_type : NULL;
    if (cache && *cache) {
        return *cache;
    }
    if (!cache) {
        key.base = element;
        key.args = NULL;
        key.arg_count = 0;
        key.shape = IRON_CONSTRUCTED_SHAPE(element_type, rank);
        if (iron_hashmap_get(&domain->constructed_types, &key, &type)) {
            return type;
        }
    }

    type = (iron_runtime_type_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_type_t));
    if (!type) {
        return NULL;
    }
    memset(type, 0, sizeof(*type));
    type->element = element;
    type->element_type = element_type;
    type->alignment = (iron_u32)sizeof(void *);
    type->instance_size = (iron_u32)sizeof(void *);
    type->load_level = IRON_LOAD_COMPLETE;
    if (element_type == IRON_TYPE_SZARRAY || element_type == IRON_TYPE_ARRAY) {
        type->kind = IRON_KIND_ARRAY;
        type->array_rank = element_type == IRON_TYPE_SZARRAY ? 1 : rank;
        type->base_type = domain->well_known_types[IRON_WELL_KNOWN_ARRAY];
        type->instance_size = (iron_u32)(sizeof(iron_u32) + sizeof(void *));
    } else {
        type->kind = element_type == IRON_TYPE_PTR ? IRON_KIND_POINTER : IRON_KIND_BYREF;
    }

    if (!iron_constructed_type_publish(domain, type)) {
        iron_free(domain->allocator, type, sizeof(*type));
        return NULL;
    }
    if (cache) {
        *cache = type;
    }
    return type;
}

iron_runtime_type_t *iron_type_make_array(iron_domain_t *domain,
                                          iron_runtime_type_t *element,
                                          iron_u32 rank)
{
    if (!domain || !element || rank == 0 || rank > IRON_ARRAY_MAX_RANK) {
        return NULL;
    }
    return rank == 1 ? make_element_type(domain, element, IRON_TYPE_SZARRAY, 1) : make_element_type(domain, element, IRON_TYPE_ARRAY, rank);
}

iron_runtime_type_t *iron_type_make_mdarray(iron_domain_t *domain,
                                            iron_runtime_type_t *element,
                                            iron_u32 rank)
{
    if (!domain || !element || rank == 0 || rank > IRON_ARRAY_MAX_RANK) {
        return NULL;
    }
    return make_element_type(domain, element, IRON_TYPE_ARRAY, rank);
}

iron_runtime_type_t *iron_type_make_pointer(iron_domain_t *domain,
                                            iron_runtime_type_t *element)
{
    return domain && element ? make_element_type(domain, element, IRON_TYPE_PTR, 0) : NULL;
}

iron_runtime_type_t *iron_type_make_byref(iron_domain_t *domain,
                                          iron_runtime_type_t *element)
{
    return domain && element ? make_element_type(domain, element, IRON_TYPE_BYREF, 0) : NULL;
}
