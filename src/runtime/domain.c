/*
 * IronNet CLR Interpreter
 * domain.c - Application domains: assembly list, type lookup by name, descriptor registry
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

static iron_u32 generic_method_inst_hash(const void *key, iron_size key_size)
{
    const struct iron_generic_method_inst *instantiation;
    iron_u32 hash;
    iron_u32 argument_index;

    (void)key_size;
    instantiation = (const struct iron_generic_method_inst *)key;
    hash = iron_hash_ptr(&instantiation->definition, sizeof(instantiation->definition));
    for (argument_index = 0; argument_index < instantiation->arg_count; argument_index++) {
        hash = hash * 16777619U ^ iron_hash_ptr(&instantiation->args[argument_index], sizeof(instantiation->args[argument_index]));
    }
    return hash ^ instantiation->arg_count;
}

static iron_bool generic_method_inst_equals(const void *left, const void *right, iron_size key_size)
{
    const struct iron_generic_method_inst *left_instantiation;
    const struct iron_generic_method_inst *right_instantiation;
    iron_u32 argument_index;

    (void)key_size;
    left_instantiation = (const struct iron_generic_method_inst *)left;
    right_instantiation = (const struct iron_generic_method_inst *)right;
    if (left_instantiation->definition != right_instantiation->definition || left_instantiation->arg_count != right_instantiation->arg_count) {
        return IRON_FALSE;
    }

    for (argument_index = 0; argument_index < left_instantiation->arg_count; argument_index++) {
        if (left_instantiation->args[argument_index] != right_instantiation->args[argument_index]) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

iron_bool iron_domain_register_descriptor(iron_domain_t *domain, iron_runtime_type_t *type)
{
    return domain && type && iron_pointer_set_add(&domain->type_descriptors, type);
}

void iron_domain_unregister_descriptor(iron_domain_t *domain, iron_runtime_type_t *type)
{
    if (domain && type) {
        iron_pointer_set_remove(&domain->type_descriptors, type);
    }
}

iron_result_t iron_domain_create(iron_domain_t **out_domain,
                                 const iron_domain_config_t *config,
                                 iron_allocator_t *alloc)
{
    iron_domain_t *domain;

    if (!out_domain) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }

    if (!alloc) alloc = iron_system_allocator();

    domain = (iron_domain_t *)iron_alloc(alloc, sizeof(iron_domain_t));
    if (!domain) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate domain");
    }

    memset(domain, 0, sizeof(iron_domain_t));
    domain->allocator = alloc;
    if (!IRON_RESULT_OK(iron_mutex_init(&domain->type_init_lock))) {
        iron_free(alloc, domain, sizeof(iron_domain_t));
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to create the type initializer lock");
    }
    if (!IRON_RESULT_OK(iron_cond_init(&domain->type_init_done))) {
        iron_mutex_destroy(&domain->type_init_lock);
        iron_free(alloc, domain, sizeof(iron_domain_t));
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to create the type initializer condition");
    }
    
    /* Initialize interner FIRST before using it */
    iron_interner_init(&domain->interner, alloc);
    
    if (config) {
        iron_u32 path_index;

        domain->name = config->name ? 
            iron_intern_cstr(&domain->interner, config->name) : "DefaultDomain";
        domain->base_path = config->base_path ?
            iron_intern_cstr(&domain->interner, config->base_path) : ".";

        if (config->assembly_path_count > 0) {
            domain->assembly_paths = (const char **)iron_alloc(alloc, config->assembly_path_count * sizeof(const char *));
            if (!domain->assembly_paths) {
                iron_cond_destroy(&domain->type_init_done);
                iron_mutex_destroy(&domain->type_init_lock);
                iron_interner_destroy(&domain->interner);
                iron_free(alloc, domain, sizeof(iron_domain_t));
                return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to copy assembly search paths");
            }

            for (path_index = 0; path_index < config->assembly_path_count; path_index++) {
                domain->assembly_paths[path_index] = iron_intern_cstr(&domain->interner, config->assembly_paths[path_index]);
            }

            domain->assembly_path_count = config->assembly_path_count;
        }

        domain->load_callback = config->load_callback;
        domain->load_callback_data = config->load_callback_data;
    } else {
        domain->name = "DefaultDomain";
        domain->base_path = ".";
    }

    /* Initialize type cache */
    iron_hashmap_init(&domain->type_cache, alloc,
                      sizeof(const char*), sizeof(iron_runtime_type_t*),
                      iron_hash_string, iron_string_eq);

    iron_constructed_types_init(domain);

    iron_pointer_set_init(&domain->type_descriptors, alloc);
    
    iron_hashmap_init(&domain->generic_method_cache, alloc,
                      sizeof(struct iron_generic_method_inst), sizeof(iron_runtime_method_t *),
                      generic_method_inst_hash, generic_method_inst_equals);
    
    *out_domain = domain;
    return IRON_SUCCESS;
}

void iron_domain_destroy(iron_domain_t *domain)
{
    iron_u32 i;
    
    if (!domain) return;

    for (i = 0; i < domain->generic_method_cache.capacity; i++) {
        const void *value = iron_hashmap_slot_value(&domain->generic_method_cache, i);
        iron_runtime_method_t *method;

        if (!value) {
            continue;
        }

        memcpy(&method, value, sizeof(method));
        iron_method_release(domain, method, IRON_FALSE);
        iron_free(domain->allocator, method, sizeof(iron_runtime_method_t));
    }

    /* Constructed types are owned by the domain rather than an assembly. */
    iron_constructed_types_destroy(domain);

    /* Free assemblies */
    for (i = 0; i < domain->assembly_count; i++) {
        iron_assembly_free(domain->assemblies[i]);
    }
    if (domain->assemblies) {
        iron_free(domain->allocator, domain->assemblies,
                  domain->assembly_capacity * sizeof(iron_assembly_t*));
    }

    if (domain->assembly_paths) {
        iron_free(domain->allocator, (void *)domain->assembly_paths, domain->assembly_path_count * sizeof(const char *));
    }

    if (domain->thread_static_types) {
        iron_free(domain->allocator, domain->thread_static_types, domain->thread_static_type_capacity * sizeof(iron_runtime_type_t *));
    }
    if (domain->static_root_types) {
        iron_free(domain->allocator, domain->static_root_types, domain->static_root_type_capacity * sizeof(iron_runtime_type_t *));
    }
    if (domain->monitored_types) {
        iron_free(domain->allocator, domain->monitored_types, domain->monitored_type_capacity * sizeof(iron_runtime_type_t *));
    }

    /* Free caches */
    iron_hashmap_destroy(&domain->type_cache);
    iron_pointer_set_destroy(&domain->type_descriptors);
    iron_hashmap_destroy(&domain->generic_method_cache);
    iron_interner_destroy(&domain->interner);
    iron_cond_destroy(&domain->type_init_done);
    iron_mutex_destroy(&domain->type_init_lock);

    iron_free(domain->allocator, domain, sizeof(iron_domain_t));
}

void iron_domain_add_search_path(iron_domain_t *domain, const char *path)
{
    const char **new_paths;
    iron_u32 new_count;
    
    if (!domain || !path) return;
    
    new_count = domain->assembly_path_count + 1;
    new_paths = (const char **)iron_alloc(domain->allocator, 
                                           new_count * sizeof(const char *));
    if (!new_paths) return;
    
    /* Copy existing paths */
    if (domain->assembly_paths && domain->assembly_path_count > 0) {
        iron_u32 i;
        for (i = 0; i < domain->assembly_path_count; i++) {
            new_paths[i] = domain->assembly_paths[i];
        }
        iron_free(domain->allocator, (void *)domain->assembly_paths,
                  domain->assembly_path_count * sizeof(const char *));
    }

    /* Add new path (interned for memory efficiency) */
    new_paths[domain->assembly_path_count] = iron_intern_cstr(&domain->interner, path);
    
    domain->assembly_paths = new_paths;
    domain->assembly_path_count = new_count;
}

static iron_result_t domain_register_assembly(iron_domain_t *domain, iron_assembly_t *assembly)
{
    iron_assembly_t **new_list;
    iron_u32 new_capacity;
    iron_size new_bytes;

    if (!domain || !assembly) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid domain or assembly");
    }

    if (domain->assembly_count == 0) {
        domain->corlib = assembly;
    }
    if (domain->assembly_count < domain->assembly_capacity) {
        domain->assemblies[domain->assembly_count++] = assembly;
        return IRON_SUCCESS;
    }

    new_capacity = domain->assembly_capacity ? domain->assembly_capacity * 2 : 8;
    if (new_capacity < domain->assembly_capacity || !iron_size_mul_add(new_capacity, sizeof(iron_assembly_t *), 0, &new_bytes)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Assembly list capacity overflow");
    }

    new_list = (iron_assembly_t **)iron_realloc(domain->allocator,
                                                 domain->assemblies,
                                                 domain->assembly_capacity * sizeof(iron_assembly_t *),
                                                 new_bytes);
    if (!new_list) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to grow assembly list");
    }

    domain->assemblies = new_list;
    domain->assembly_capacity = new_capacity;
    domain->assemblies[domain->assembly_count++] = assembly;
    return IRON_SUCCESS;
}

iron_result_t iron_domain_load_assembly(iron_domain_t *domain,
                                        const char *path,
                                        iron_assembly_t **out_assembly)
{
    iron_result_t result;
    iron_assembly_t *assembly;
    
    if (!domain || !path || !out_assembly) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    result = iron_assembly_load(&assembly, domain, path);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    
    result = domain_register_assembly(domain, assembly);
    if (!IRON_RESULT_OK(result)) {
        iron_assembly_free(assembly);
        return result;
    }

    *out_assembly = assembly;
    
    return IRON_SUCCESS;
}

iron_result_t iron_domain_load_assembly_memory(iron_domain_t *domain,
                                               const iron_u8 *data,
                                               iron_size size,
                                               iron_assembly_t **out_assembly)
{
    iron_assembly_t *assembly;
    iron_result_t result;

    if (!domain || !data || size == 0 || !out_assembly) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }

    result = iron_assembly_load_memory(&assembly, domain, data, size);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    result = domain_register_assembly(domain, assembly);
    if (!IRON_RESULT_OK(result)) {
        iron_assembly_free(assembly);
        return result;
    }

    *out_assembly = assembly;
    return IRON_SUCCESS;
}

iron_assembly_t *iron_domain_find_assembly(iron_domain_t *domain, const char *name)
{
    iron_u32 i;
    
    if (!domain || !name) return NULL;
    
    for (i = 0; i < domain->assembly_count; i++) {
        if (domain->assemblies[i] && domain->assemblies[i]->name &&
            strcmp(domain->assemblies[i]->name, name) == 0) {
            return domain->assemblies[i];
        }
    }
    
    return NULL;
}

iron_runtime_type_t *iron_domain_find_type(iron_domain_t *domain,
                                            const char *full_name)
{
    iron_runtime_type_t *type = NULL;
    const char *name;
    iron_size namespace_length;
    iron_u32 i;

    if (!domain || !full_name) return NULL;

    if (iron_hashmap_get(&domain->type_cache, &full_name, &type)) {
        return type;
    }

    /* "System.Console": the namespace ends at the last dot. */
    name = strrchr(full_name, '.');
    namespace_length = name ? (iron_size)(name - full_name) : 0;
    name = name ? name + 1 : full_name;
    for (i = 0; i < domain->assembly_count; i++) {
        type = iron_assembly_find_type_counted(domain->assemblies[i], full_name, namespace_length, name);
        if (type) {
            const char *interned_name = iron_intern_cstr(&domain->interner, full_name);

            iron_hashmap_set(&domain->type_cache, &interned_name, &type);
            return type;
        }
    }

    return NULL;
}

iron_bool iron_domain_bind_context(iron_domain_t *domain, iron_exec_context_t *ctx)
{
    if (!domain || !ctx || (domain->exec_context && domain->exec_context != ctx)) {
        return IRON_FALSE;
    }
    domain->exec_context = ctx;
    return IRON_TRUE;
}

void iron_domain_unbind_context(iron_domain_t *domain, iron_exec_context_t *ctx)
{
    if (domain && domain->exec_context == ctx) {
        domain->exec_context = NULL;
    }
}

/* The first size of the domain's lists of types (thread_static_types, static_root_types, monitored_types); they double
 * when full. */
#define DOMAIN_TYPE_LIST_FIRST_CAPACITY 16u

iron_result_t iron_domain_reserve_type_list(iron_domain_t *domain, iron_runtime_type_t ***types, iron_u32 count, iron_u32 *capacity)
{
    iron_u32 grown;
    iron_runtime_type_t **list;
    iron_size bytes;

    if (count < *capacity) {
        return IRON_SUCCESS;
    }
    grown = *capacity != 0 ? *capacity * 2 : DOMAIN_TYPE_LIST_FIRST_CAPACITY;
    if (grown <= *capacity || !iron_size_mul_add(grown, sizeof(*list), 0, &bytes)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Too many types in a list of the domain");
    }
    list = (iron_runtime_type_t **)iron_realloc(domain->allocator, *types, *capacity * sizeof(*list), bytes);
    if (!list) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to grow a list of types of the domain");
    }
    *types = list;
    *capacity = grown;
    return IRON_SUCCESS;
}
