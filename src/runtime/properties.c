/*
 * IronNet CLR Interpreter
 * properties.c - Property and event descriptors
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

iron_result_t iron_property_load_signature(iron_runtime_property_t *property)
{
    iron_assembly_t *assembly;
    iron_property_row_t row;
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_call_conv_t calling_convention;
    iron_runtime_type_t **type_arguments;
    iron_u32 type_argument_count;
    iron_u32 generic_parameter_count;
    iron_u32 parameter_count;
    iron_u32 parameter_index;
    iron_result_t result;

    if (!property) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null property");
    }
    if (property->signature_loaded) {
        return IRON_SUCCESS;
    }
    if (property->signature_loading) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Recursive property signature resolution");
    }
    if (!property->declaring_type || !property->declaring_type->module || !property->declaring_type->module->assembly) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Property has no metadata context");
    }

    assembly = property->declaring_type->module->assembly;
    result = iron_metadata_read_row(&assembly->metadata, property->token, &row);
    if (!IRON_RESULT_OK(result) || !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, row.type, &signature, &signature_size))) {
        return !IRON_RESULT_OK(result) ? result : IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot read a property signature");
    }

    property->signature_loading = IRON_TRUE;
    iron_sig_init(&reader, signature, signature_size);
    result = iron_sig_read_method_header(&reader, &calling_convention, &generic_parameter_count, &parameter_count);
    if (!IRON_RESULT_OK(result) || (calling_convention & IRON_CALL_KIND_MASK) != IRON_CALL_PROPERTY || generic_parameter_count != 0) {
        property->signature_loading = IRON_FALSE;
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invalid property signature header");
    }

    type_arguments = property->declaring_type->is_generic_instance ? property->declaring_type->generic_args : property->declaring_type->generic_params;
    type_argument_count = property->declaring_type->is_generic_instance ? property->declaring_type->generic_arg_count : property->declaring_type->generic_param_count;
    property->property_type = iron_signature_resolve_type(assembly, &reader, type_arguments, type_argument_count, NULL, 0, NULL, NULL);
    if (!property->property_type) {
        property->signature_loading = IRON_FALSE;
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a property type");
    }

    property->index_param_count = parameter_count;
    if (parameter_count != 0) {
        property->index_params = (iron_runtime_param_t **)iron_alloc(assembly->allocator, (iron_size)parameter_count * sizeof(iron_runtime_param_t *));
        if (!property->index_params) {
            property->signature_loading = IRON_FALSE;
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate property index parameters");
        }
        memset(property->index_params, 0, (iron_size)parameter_count * sizeof(iron_runtime_param_t *));
    }

    for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
        iron_runtime_param_t *parameter;

        parameter = (iron_runtime_param_t *)iron_alloc(assembly->allocator, sizeof(iron_runtime_param_t));
        if (!parameter) {
            iron_params_free(assembly->allocator, property->index_params, parameter_count);
            property->index_params = NULL;
            property->index_param_count = 0;
            property->signature_loading = IRON_FALSE;
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a property index parameter");
        }

        memset(parameter, 0, sizeof(*parameter));
        parameter->sequence = (iron_u16)(parameter_index + 1);
        parameter->param_type = iron_signature_resolve_type(assembly, &reader, type_arguments, type_argument_count, NULL, 0, NULL, NULL);
        if (!parameter->param_type) {
            iron_free(assembly->allocator, parameter, sizeof(*parameter));
            iron_params_free(assembly->allocator, property->index_params, parameter_count);
            property->index_params = NULL;
            property->index_param_count = 0;
            property->signature_loading = IRON_FALSE;
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a property index parameter type");
        }
        property->index_params[parameter_index] = parameter;
    }

    if (reader.pos != reader.size) {
        iron_params_free(assembly->allocator, property->index_params, parameter_count);
        property->index_params = NULL;
        property->index_param_count = 0;
        property->signature_loading = IRON_FALSE;
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Property signature has trailing data");
    }

    property->signature_loading = IRON_FALSE;
    property->signature_loaded = IRON_TRUE;
    return IRON_SUCCESS;
}

static iron_u32 property_list_metadata_index(iron_assembly_t *assembly, iron_u32 list_index)
{
    if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_PTR) != 0) {
        iron_property_ptr_row_t pointer_row;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_PTR, list_index), &pointer_row))) {
            return 0;
        }
        return pointer_row.property;
    }

    return list_index;
}

iron_runtime_property_t *iron_property_resolve_token(iron_module_t *module, iron_token_t token)
{
    iron_assembly_t *assembly;
    iron_runtime_property_t *property;
    iron_property_row_t row;
    iron_u32 row_index;
    iron_u32 row_count;
    iron_u32 map_count;
    iron_u32 map_index;
    iron_result_t result;

    if (!module || !module->assembly || IRON_TOKEN_TABLE(token) != IRON_TABLE_PROPERTY || IRON_TOKEN_INDEX(token) == 0) {
        return NULL;
    }

    assembly = module->assembly;
    row_index = IRON_TOKEN_INDEX(token);
    row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY);
    if (row_index > row_count) {
        return NULL;
    }

    if (!assembly->properties) {
        assembly->properties = (iron_runtime_property_t *)iron_alloc(assembly->allocator, (iron_size)row_count * sizeof(iron_runtime_property_t));
        if (!assembly->properties) {
            return NULL;
        }
        memset(assembly->properties, 0, (iron_size)row_count * sizeof(iron_runtime_property_t));
        assembly->property_count = row_count;
    }

    property = &assembly->properties[row_index - 1];
    if (property->name) {
        return property;
    }

    result = iron_metadata_read_row(&assembly->metadata, token, &row);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }
    property->token = token;
    property->name = iron_metadata_get_string(&assembly->metadata, row.name);
    property->attrs = row.flags;

    map_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_MAP);
    for (map_index = 1; map_index <= map_count; map_index++) {
        iron_property_map_row_t map;
        iron_u32 list_start;
        iron_u32 list_end;
        iron_u32 list_index;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_MAP, map_index), &map))) {
            continue;
        }
        list_start = map.property_list;
        if (map_index < map_count) {
            iron_property_map_row_t next_map;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_MAP, map_index + 1), &next_map))) {
                continue;
            }
            list_end = next_map.property_list;
        } else {
            iron_u32 pointer_count;

            pointer_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_PTR);
            list_end = (pointer_count != 0 ? pointer_count : row_count) + 1;
        }

        for (list_index = list_start; list_index < list_end; list_index++) {
            if (property_list_metadata_index(assembly, list_index) == row_index) {
                property->declaring_type = iron_type_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, map.parent));
                break;
            }
        }
        if (property->declaring_type) {
            break;
        }
    }
    if (!property->declaring_type) {
        property->name = NULL;
        return NULL;
    }

    {
        iron_u32 semantics_end;
        iron_u32 semantics_index;
        iron_u32 association_key;

        semantics_index = 1;
        semantics_end = 1;
        if (iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_SEMANTICS, token, &association_key)) {
            iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_METHOD_SEMANTICS, association_key, &semantics_index, &semantics_end);
        }
        for (; semantics_index < semantics_end; semantics_index++) {
            iron_method_semantics_row_t semantics;
            iron_token_t association;
            iron_runtime_method_t *accessor;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_SEMANTICS, semantics_index), &semantics))) {
                continue;
            }
            association = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_HAS_SEMANTICS, semantics.association);
            if (association != token) {
                continue;
            }

            accessor = iron_method_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, semantics.method));
            if (!accessor) {
                property->name = NULL;
                return NULL;
            }
            if ((semantics.semantics & IRON_SEMANTICS_GETTER) != 0) {
                property->getter = accessor;
                accessor->kind = IRON_METHOD_PROPERTY_GET;
            }
            if ((semantics.semantics & IRON_SEMANTICS_SETTER) != 0) {
                property->setter = accessor;
                accessor->kind = IRON_METHOD_PROPERTY_SET;
            }
        }
    }

    return property;
}

static iron_u32 event_list_metadata_index(iron_assembly_t *assembly, iron_u32 list_index)
{
    if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_PTR) != 0) {
        iron_event_ptr_row_t pointer_row;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_PTR, list_index), &pointer_row))) {
            return 0;
        }
        return pointer_row.event;
    }

    return list_index;
}

iron_runtime_type_t *iron_event_resolve_type(iron_assembly_t *assembly,
                                               iron_runtime_type_t *declaring_type,
                                               iron_token_t type_token)
{
    iron_runtime_type_t **type_arguments;
    iron_u32 type_argument_count;

    if (IRON_TOKEN_TABLE(type_token) != IRON_TABLE_TYPE_SPEC) {
        return iron_type_resolve_token(assembly->module, type_token);
    }

    type_arguments = declaring_type->is_generic_instance ? declaring_type->generic_args : declaring_type->generic_params;
    type_argument_count = declaring_type->is_generic_instance ? declaring_type->generic_arg_count : declaring_type->generic_param_count;
    return iron_type_spec_resolve(assembly, type_token, type_arguments, type_argument_count);
}

iron_runtime_event_t *iron_event_resolve_token(iron_module_t *module, iron_token_t token)
{
    iron_assembly_t *assembly;
    iron_runtime_event_t *event;
    iron_event_row_t row;
    iron_u32 row_index;
    iron_u32 row_count;
    iron_u32 map_count;
    iron_u32 map_index;
    iron_result_t result;

    if (!module || !module->assembly || IRON_TOKEN_TABLE(token) != IRON_TABLE_EVENT || IRON_TOKEN_INDEX(token) == 0) {
        return NULL;
    }

    assembly = module->assembly;
    row_index = IRON_TOKEN_INDEX(token);
    row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT);
    if (row_index > row_count) {
        return NULL;
    }

    if (!assembly->events) {
        assembly->events = (iron_runtime_event_t *)iron_alloc(assembly->allocator, (iron_size)row_count * sizeof(iron_runtime_event_t));
        if (!assembly->events) {
            return NULL;
        }
        memset(assembly->events, 0, (iron_size)row_count * sizeof(iron_runtime_event_t));
        assembly->event_count = row_count;
    }

    event = &assembly->events[row_index - 1];
    if (event->name) {
        return event;
    }

    result = iron_metadata_read_row(&assembly->metadata, token, &row);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }
    event->token = token;
    event->name = iron_metadata_get_string(&assembly->metadata, row.name);
    event->attrs = row.event_flags;

    map_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_MAP);
    for (map_index = 1; map_index <= map_count; map_index++) {
        iron_event_map_row_t map;
        iron_u32 list_start;
        iron_u32 list_end;
        iron_u32 list_index;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_MAP, map_index), &map))) {
            continue;
        }
        list_start = map.event_list;
        if (map_index < map_count) {
            iron_event_map_row_t next_map;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_MAP, map_index + 1), &next_map))) {
                continue;
            }
            list_end = next_map.event_list;
        } else {
            iron_u32 pointer_count;

            pointer_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_PTR);
            list_end = (pointer_count != 0 ? pointer_count : row_count) + 1;
        }

        for (list_index = list_start; list_index < list_end; list_index++) {
            if (event_list_metadata_index(assembly, list_index) == row_index) {
                event->declaring_type = iron_type_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, map.parent));
                break;
            }
        }
        if (event->declaring_type) {
            break;
        }
    }
    if (!event->declaring_type) {
        event->name = NULL;
        return NULL;
    }

    event->event_type_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, row.event_type);
    event->event_type = iron_event_resolve_type(assembly, event->declaring_type, event->event_type_token);
    if (!event->event_type) {
        event->name = NULL;
        return NULL;
    }

    {
        iron_u32 semantics_end;
        iron_u32 semantics_index;
        iron_u32 association_key;

        semantics_index = 1;
        semantics_end = 1;
        if (iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_SEMANTICS, token, &association_key)) {
            iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_METHOD_SEMANTICS, association_key, &semantics_index, &semantics_end);
        }
        for (; semantics_index < semantics_end; semantics_index++) {
            iron_method_semantics_row_t semantics;
            iron_token_t association;
            iron_runtime_method_t *accessor;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_SEMANTICS, semantics_index), &semantics))) {
                continue;
            }
            association = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_HAS_SEMANTICS, semantics.association);
            if (association != token) {
                continue;
            }

            accessor = iron_method_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, semantics.method));
            if (!accessor) {
                event->name = NULL;
                return NULL;
            }
            if ((semantics.semantics & IRON_SEMANTICS_ADD_ON) != 0) {
                event->add_method = accessor;
                accessor->kind = IRON_METHOD_EVENT_ADD;
            }
            if ((semantics.semantics & IRON_SEMANTICS_REMOVE_ON) != 0) {
                event->remove_method = accessor;
                accessor->kind = IRON_METHOD_EVENT_REMOVE;
            }
            if ((semantics.semantics & IRON_SEMANTICS_FIRE) != 0) {
                event->raise_method = accessor;
                accessor->kind = IRON_METHOD_EVENT_RAISE;
            }
        }
    }

    return event;
}
