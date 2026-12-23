/*
 * IronNet CLR Interpreter
 * assembly.c - Assembly loading, release and entry point
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

static iron_result_t initialize_assembly_metadata(iron_assembly_t *assembly)
{
    iron_assembly_row_t assembly_row;
    iron_module_row_t module_row;
    iron_result_t result;

    result = iron_metadata_init(&assembly->metadata, &assembly->image, assembly->allocator);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_ASSEMBLY) > 0) {
        result = iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_ASSEMBLY, 1), &assembly_row);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }

        assembly->name = iron_metadata_get_string(&assembly->metadata, assembly_row.name);
        assembly->culture = iron_metadata_get_string(&assembly->metadata, assembly_row.culture);
        assembly->major_version = assembly_row.major_version;
        assembly->minor_version = assembly_row.minor_version;
        assembly->build_number = assembly_row.build_number;
        assembly->revision_number = assembly_row.revision_number;
        assembly->flags = assembly_row.flags;
        if (assembly_row.public_key != 0) {
            result = iron_metadata_get_blob(&assembly->metadata, assembly_row.public_key, &assembly->public_key, &assembly->public_key_size);
            if (!IRON_RESULT_OK(result)) {
                return result;
            }
        }
    }

    assembly->module = (iron_module_t *)iron_alloc(assembly->allocator, sizeof(iron_module_t));
    if (!assembly->module) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate assembly module");
    }

    memset(assembly->module, 0, sizeof(iron_module_t));
    assembly->module->assembly = assembly;

    if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_MODULE) == 0) {
        return IRON_SUCCESS;
    }

    result = iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_MODULE, 1), &module_row);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    assembly->module->name = iron_metadata_get_string(&assembly->metadata, module_row.name);
    {
        const iron_u8 *mvid;

        mvid = iron_metadata_get_guid(&assembly->metadata, module_row.mvid);
        if (mvid) {
            memcpy(assembly->module->mvid, mvid, sizeof(assembly->module->mvid));
        }
    }

    return IRON_SUCCESS;
}

static void free_unregistered_assembly(iron_assembly_t *assembly)
{
    if (!assembly) {
        return;
    }

    if (assembly->module) {
        iron_free(assembly->allocator, assembly->module, sizeof(iron_module_t));
        assembly->module = NULL;
    }

    iron_metadata_free(&assembly->metadata);
    iron_pe_free(&assembly->image);
    iron_free(assembly->allocator, assembly, sizeof(iron_assembly_t));
}

iron_result_t iron_assembly_load(iron_assembly_t **out_assembly,
                                 iron_domain_t *domain,
                                 const char *path)
{
    iron_result_t result;
    iron_assembly_t *assembly;
    
    if (!out_assembly || !domain || !path) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    assembly = (iron_assembly_t *)iron_alloc(domain->allocator, sizeof(iron_assembly_t));
    if (!assembly) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate assembly");
    }
    
    memset(assembly, 0, sizeof(iron_assembly_t));
    assembly->domain = domain;
    assembly->allocator = domain->allocator;
    assembly->location = iron_intern_cstr(&domain->interner, path);
    if (!assembly->location) {
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to retain the assembly location");
    }
    
    /* Load PE image */
    result = iron_pe_load_file(&assembly->image, path, domain->allocator);
    if (!IRON_RESULT_OK(result)) {
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return result;
    }
    
    /* Check if it's a CLI image */
    if (!iron_pe_is_cli(&assembly->image)) {
        iron_pe_free(&assembly->image);
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return IRON_ERROR(IRON_ERR_NOT_CLI_IMAGE, "Not a CLI assembly");
    }
    
    result = initialize_assembly_metadata(assembly);
    if (!IRON_RESULT_OK(result)) {
        free_unregistered_assembly(assembly);
        return result;
    }
    
    *out_assembly = assembly;
    return IRON_SUCCESS;
}

iron_result_t iron_assembly_load_memory(iron_assembly_t **out_assembly,
                                        iron_domain_t *domain,
                                        const iron_u8 *data,
                                        iron_size size)
{
    iron_result_t result;
    iron_assembly_t *assembly;
    
    if (!out_assembly || !domain || !data || size == 0) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    assembly = (iron_assembly_t *)iron_alloc(domain->allocator, sizeof(iron_assembly_t));
    if (!assembly) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate assembly");
    }
    
    memset(assembly, 0, sizeof(iron_assembly_t));
    assembly->domain = domain;
    assembly->allocator = domain->allocator;
    assembly->location = iron_intern_cstr(&domain->interner, "");
    if (!assembly->location) {
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to initialize the in-memory assembly location");
    }
    
    /* Load PE image from memory */
    result = iron_pe_load(&assembly->image, data, size, IRON_TRUE, domain->allocator);
    if (!IRON_RESULT_OK(result)) {
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return result;
    }
    
    /* Check if it's a CLI image */
    if (!iron_pe_is_cli(&assembly->image)) {
        iron_pe_free(&assembly->image);
        iron_free(domain->allocator, assembly, sizeof(iron_assembly_t));
        return IRON_ERROR(IRON_ERR_NOT_CLI_IMAGE, "Not a CLI assembly");
    }
    
    result = initialize_assembly_metadata(assembly);
    if (!IRON_RESULT_OK(result)) {
        free_unregistered_assembly(assembly);
        return result;
    }
    
    *out_assembly = assembly;
    return IRON_SUCCESS;
}

void iron_assembly_free(iron_assembly_t *assembly)
{
    iron_u32 type_index;
    iron_u32 method_index;

    if (!assembly) return;

    if (assembly->type_ref_cache) {
        iron_free(assembly->allocator, assembly->type_ref_cache, (iron_size)assembly->type_ref_cache_count * sizeof(iron_runtime_type_t *));
        assembly->type_ref_cache = NULL;
    }

    if (assembly->types) {
        for (type_index = 0; type_index < assembly->type_count; type_index++) {
            iron_runtime_type_t *type;

            type = &assembly->types[type_index];
            iron_domain_unregister_descriptor(assembly->domain, type);
            if (type->fields) {
                iron_free(assembly->allocator, type->fields, type->field_count * sizeof(iron_runtime_field_t *));
            }
            if (type->methods) {
                iron_free(assembly->allocator, type->methods, type->method_count * sizeof(iron_runtime_method_t *));
            }
            if (type->properties) {
                iron_free(assembly->allocator, type->properties, type->property_count * sizeof(iron_runtime_property_t *));
            }
            if (type->events) {
                iron_free(assembly->allocator, type->events, type->event_count * sizeof(iron_runtime_event_t *));
            }
            if (type->nested_types) {
                iron_free(assembly->allocator, type->nested_types, type->nested_type_count * sizeof(iron_runtime_type_t *));
            }
            if (type->interfaces) {
                iron_free(assembly->allocator, type->interfaces, type->interface_count * sizeof(iron_runtime_type_t *));
            }
            iron_token_cache_release(&type->dispatch_cache);
            iron_gc_type_release(assembly->allocator, type);
            iron_type_free_method_table(assembly->allocator, type);
            if (type->static_data) {
                iron_free(assembly->allocator, type->static_data, type->static_data_size);
            }
            if (type->generic_params) {
                iron_generic_parameters_free(assembly->allocator, type->generic_params, type->generic_param_count);
            }
        }

        iron_free(assembly->allocator, assembly->types, assembly->type_count * sizeof(iron_runtime_type_t));
    }

    if (assembly->methods) {
        for (method_index = 0; method_index < assembly->method_count; method_index++) {
            iron_runtime_method_t *method;

            method = &assembly->methods[method_index];
            iron_method_release(assembly->domain, method, IRON_TRUE);
        }

        iron_free(assembly->allocator, assembly->methods, assembly->method_count * sizeof(iron_runtime_method_t));
    }

    if (assembly->fields) {
        iron_free(assembly->allocator, assembly->fields, assembly->field_count * sizeof(iron_runtime_field_t));
    }
    if (assembly->properties) {
        iron_u32 property_index;

        for (property_index = 0; property_index < assembly->property_count; property_index++) {
            if (assembly->properties[property_index].index_params) {
                iron_params_free(assembly->allocator,
                                         assembly->properties[property_index].index_params,
                                         assembly->properties[property_index].index_param_count);
            }
        }
        iron_free(assembly->allocator, assembly->properties, assembly->property_count * sizeof(iron_runtime_property_t));
    }
    if (assembly->events) {
        iron_free(assembly->allocator, assembly->events, assembly->event_count * sizeof(iron_runtime_event_t));
    }

    if (assembly->module) {
        if (assembly->module->types) {
            iron_free(assembly->allocator, assembly->module->types,
                      assembly->module->type_count * sizeof(iron_runtime_type_t*));
        }
        iron_free(assembly->allocator, assembly->module, sizeof(iron_module_t));
    }
    
    if (assembly->type_names_built) {
        iron_hashmap_destroy(&assembly->type_names);
    }
    for (type_index = 0; type_index < IRON_MEMBER_LIST_KINDS; type_index++) {
        if (assembly->member_maps[type_index]) {
            iron_free(assembly->allocator, assembly->member_maps[type_index],
                      ((iron_size)iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF) + 1) * sizeof(iron_u32));
        }
    }
    if (assembly->nested_starts) {
        iron_free(assembly->allocator, assembly->nested_starts, ((iron_size)iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF) + 2) * sizeof(iron_u32));
        iron_free(assembly->allocator, assembly->nested_rows, ((iron_size)iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_NESTED_CLASS) + 1) * sizeof(iron_u32));
    }
    if (assembly->references) {
        iron_free(assembly->allocator, assembly->references, (iron_size)assembly->reference_count * (sizeof(iron_assembly_t *) + 1));
    }
    iron_metadata_free(&assembly->metadata);
    iron_pe_free(&assembly->image);
    iron_free(assembly->allocator, assembly, sizeof(iron_assembly_t));
}

/* A top-level TypeDef by namespace and name (II.22.37). The namespace is a counted string, so a full name can be split
 * without copying. */
typedef struct iron_type_name_key {
    const char *namespace_;
    iron_size namespace_length;
    const char *name;
} iron_type_name_key_t;

static iron_u32 type_name_key_hash(const void *key, iron_size key_size)
{
    const iron_type_name_key_t *type_name = (const iron_type_name_key_t *)key;

    (void)key_size;
    return iron_hash_bytes(type_name->namespace_, type_name->namespace_length) * 31U ^ iron_hash_bytes(type_name->name, strlen(type_name->name));
}

static iron_bool type_name_key_equals(const void *left, const void *right, iron_size key_size)
{
    const iron_type_name_key_t *a = (const iron_type_name_key_t *)left;
    const iron_type_name_key_t *b = (const iron_type_name_key_t *)right;

    (void)key_size;
    return a->namespace_length == b->namespace_length && memcmp(a->namespace_, b->namespace_, a->namespace_length) == 0 &&
           strcmp(a->name, b->name) == 0;
}

static iron_bool type_def_is_nested(const iron_metadata_t *metadata, iron_u32 row)
{
    iron_u32 first;
    iron_u32 last;

    iron_metadata_key_rows(metadata, IRON_TABLE_NESTED_CLASS, row, &first, &last);
    for (; first < last; first++) {
        iron_nested_class_row_t nested;

        if (IRON_RESULT_OK(iron_metadata_read_row(metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, first), &nested)) && nested.nested_class == row) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Indexes the top-level TypeDef rows by namespace and name, once per assembly. A name defined twice keeps its first
 * row, which the scan this replaces also returned. */
static iron_bool build_type_name_index(iron_assembly_t *assembly)
{
    iron_u32 row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF);
    iron_u32 row;

    iron_hashmap_init(&assembly->type_names, assembly->allocator, sizeof(iron_type_name_key_t), sizeof(iron_u32), type_name_key_hash, type_name_key_equals);
    assembly->type_names_built = IRON_TRUE;
    for (row = 1; row <= row_count; row++) {
        iron_type_def_row_t type_def;
        iron_type_name_key_t key;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row), &type_def)) ||
            type_def_is_nested(&assembly->metadata, row)) {
            continue;
        }
        key.name = iron_metadata_get_string(&assembly->metadata, type_def.name);
        key.namespace_ = iron_metadata_get_string(&assembly->metadata, type_def.namespace_);
        if (!key.name || key.name[0] == '\0') {
            continue;
        }
        key.namespace_ = key.namespace_ ? key.namespace_ : "";
        key.namespace_length = strlen(key.namespace_);
        if (!iron_hashmap_get(&assembly->type_names, &key, NULL) && !iron_hashmap_set(&assembly->type_names, &key, &row)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

iron_runtime_type_t *iron_assembly_find_type_counted(iron_assembly_t *assembly, const char *namespace_, iron_size namespace_length, const char *name)
{
    iron_type_name_key_t key;
    iron_u32 row;

    if (!assembly || !assembly->module || !name) {
        return NULL;
    }
    if (!assembly->type_names_built && !build_type_name_index(assembly)) {
        return NULL;
    }
    key.namespace_ = namespace_ ? namespace_ : "";
    key.namespace_length = namespace_ ? namespace_length : 0;
    key.name = name;
    if (!iron_hashmap_get(&assembly->type_names, &key, &row)) {
        return NULL;
    }
    return iron_type_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row));
}

iron_runtime_type_t *iron_assembly_find_type(iron_assembly_t *assembly,
                                             const char *namespace_,
                                             const char *name)
{
    return iron_assembly_resolve_type(assembly, namespace_, name, 0);
}

iron_runtime_method_t *iron_assembly_get_entry_point(iron_assembly_t *assembly)
{
    iron_token_t entry_token;
    iron_runtime_method_t *method;
    
    if (!assembly) return NULL;
    
    /* Check cached entry point */
    if (assembly->entry_point) {
        return assembly->entry_point;
    }
    
    /* Get entry point token from CLI header */
    entry_token = assembly->image.cli_header.entry_point_token;
    if (entry_token == 0) {
        return NULL;
    }
    
    /* Resolve token to method */
    method = iron_resolve_method_token(assembly, entry_token);
    if (method) {
        assembly->entry_point = method;
    }
    
    return method;
}
