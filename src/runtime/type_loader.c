/*
 * IronNet CLR Interpreter
 * type_loader.c - TypeDef loading and TypeRef resolution
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

/* Array types constructed before System.Array was known (a corlib type that loads early may mention int[]) get it as
 * their base now, as every later array type does in make_array_type. */
static void adopt_array_base(iron_domain_t *domain, iron_runtime_type_t *array_base)
{
    iron_u32 slot;

    for (slot = 0; slot < domain->constructed_types.capacity; slot++) {
        const void *value = iron_hashmap_slot_value(&domain->constructed_types, slot);
        iron_runtime_type_t *type;

        if (!value) {
            continue;
        }
        memcpy(&type, value, sizeof(type));
        if (type && type->kind == IRON_KIND_ARRAY && !type->base_type) {
            type->base_type = array_base;
        }
    }
}

/* II.13 and II.14.6: a type that extends System.ValueType (other than System.Enum) is a value type, one that extends
 * System.Enum an enum, and one that extends System.Delegate or System.MulticastDelegate (other than
 * System.MulticastDelegate itself) a delegate. */
static void configure_metadata_type_kind(iron_runtime_type_t *type)
{
    const iron_runtime_type_t *base = type->base_type;

    if (!base) {
        return;
    }
    if (iron_type_is_well_known(base, IRON_WELL_KNOWN_VALUE_TYPE) && !iron_type_is_well_known(type, IRON_WELL_KNOWN_ENUM)) {
        type->kind = IRON_KIND_VALUETYPE;
    } else if (iron_type_is_well_known(base, IRON_WELL_KNOWN_ENUM)) {
        type->kind = IRON_KIND_ENUM;
    } else if ((iron_type_is_well_known(base, IRON_WELL_KNOWN_DELEGATE) || iron_type_is_well_known(base, IRON_WELL_KNOWN_MULTICAST_DELEGATE)) &&
               !iron_type_is_well_known(type, IRON_WELL_KNOWN_MULTICAST_DELEGATE)) {
        type->kind = IRON_KIND_DELEGATE;
    }
}

static void load_type_layout_metadata(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 type_row_index;
    iron_u32 row_index;
    iron_u32 row_count;

    if (!type || !type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return;
    }

    assembly = type->module->assembly;
    type_row_index = IRON_TOKEN_INDEX(type->token);
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_CLASS_LAYOUT, type_row_index, &row_index, &row_count);
    for (; row_index < row_count; row_index++) {
        iron_class_layout_row_t row;

        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_CLASS_LAYOUT, row_index), &row)) && row.parent == type_row_index) {
            type->packing_size = row.packing_size;
            type->metadata_size = row.class_size;
            break;
        }
    }

    if ((type->attrs & IRON_TYPE_LAYOUT_MASK) != IRON_TYPE_EXPLICIT_LAYOUT) {
        return;
    }

    row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_FIELD_LAYOUT);
    for (row_index = 1; row_index <= row_count; row_index++) {
        iron_field_layout_row_t row;
        iron_runtime_field_t *field;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_FIELD_LAYOUT, row_index), &row))) {
            continue;
        }

        field = iron_field_resolve_token(type->module, IRON_MAKE_TOKEN(IRON_TABLE_FIELD, row.field));
        if (field && field->declaring_type == type) {
            field->offset = row.offset;
        }
    }
}

static iron_result_t load_type_generic_metadata(iron_runtime_type_t *type)
{
    iron_result_t result;

    if (!type || !type->module || !type->module->assembly) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Cannot load generic metadata for a type without an assembly");
    }

    /* A type loaded again after a failed attempt keeps the parameters it read then: types constructed during that attempt
     * may refer to them, and they come from the same rows. */
    if (!type->generic_params) {
        result = iron_generic_parameters_load(type->module->assembly, type->token, &type->generic_params, &type->generic_param_count);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }

    {
        iron_u32 parameter_index;

        for (parameter_index = 0; parameter_index < type->generic_param_count; parameter_index++) {
            type->generic_params[parameter_index]->declaring_type = type;
        }
    }

    type->is_generic_definition = type->generic_param_count != 0;
    return IRON_SUCCESS;
}

static iron_bool load_type_interfaces(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 interface_rows;
    iron_u32 row_index;
    iron_u32 interface_count;
    iron_u32 interface_index;

    if (!type || !type->module || !type->module->assembly) {
        return IRON_FALSE;
    }

    assembly = type->module->assembly;
    interface_count = 0;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_INTERFACE_IMPL, IRON_TOKEN_INDEX(type->token), &row_index, &interface_rows);
    for (; row_index < interface_rows; row_index++) {
        iron_interface_impl_row_t row;

        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_INTERFACE_IMPL, row_index), &row)) &&
            IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row.class_) == type->token) {
            interface_count++;
        }
    }

    if (interface_count == 0) {
        return IRON_TRUE;
    }

    type->interfaces = (iron_runtime_type_t **)iron_alloc(assembly->allocator, interface_count * sizeof(iron_runtime_type_t *));
    if (!type->interfaces) {
        return IRON_FALSE;
    }

    interface_index = 0;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_INTERFACE_IMPL, IRON_TOKEN_INDEX(type->token), &row_index, &interface_rows);
    for (; row_index < interface_rows; row_index++) {
        iron_interface_impl_row_t row;
        iron_token_t interface_token;
        iron_runtime_type_t *interface_type;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_INTERFACE_IMPL, row_index), &row)) ||
            IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row.class_) != type->token) {
            continue;
        }

        interface_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, row.interface_);
        if (IRON_TOKEN_TABLE(interface_token) == IRON_TABLE_TYPE_SPEC) {
            interface_type = iron_type_spec_resolve(assembly, interface_token, type->generic_params, type->generic_param_count);
        } else {
            interface_type = iron_type_resolve_token(type->module, interface_token);
        }

        if (!interface_type) {
            iron_free(assembly->allocator, type->interfaces, interface_count * sizeof(iron_runtime_type_t *));
            type->interfaces = NULL;
            return IRON_FALSE;
        }

        type->interfaces[interface_index++] = interface_type;
    }

    type->interface_count = interface_index;
    return IRON_TRUE;
}

static iron_bool load_type_properties(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 property_map_count;
    iron_u32 property_map_index;
    iron_u32 property_start;
    iron_u32 property_end;
    iron_u32 property_index;

    if (!type || !type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return IRON_FALSE;
    }

    assembly = type->module->assembly;
    property_map_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_MAP);
    property_start = 0;
    property_end = 0;
    for (property_map_index = 1; property_map_index <= property_map_count; property_map_index++) {
        iron_property_map_row_t map;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_MAP, property_map_index), &map)) ||
            map.parent != IRON_TOKEN_INDEX(type->token)) {
            continue;
        }

        property_start = map.property_list;
        if (property_map_index < property_map_count) {
            iron_property_map_row_t next_map;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_MAP, property_map_index + 1), &next_map))) {
                return IRON_FALSE;
            }
            property_end = next_map.property_list;
        } else {
            iron_u32 property_pointer_count;

            property_pointer_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_PTR);
            property_end = (property_pointer_count != 0 ? property_pointer_count : iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY)) + 1;
        }
        break;
    }

    if (property_start == 0 || property_end <= property_start) {
        return IRON_TRUE;
    }

    type->property_count = property_end - property_start;
    type->properties = (iron_runtime_property_t **)iron_alloc(assembly->allocator, (iron_size)type->property_count * sizeof(iron_runtime_property_t *));
    if (!type->properties) {
        type->property_count = 0;
        return IRON_FALSE;
    }
    memset(type->properties, 0, (iron_size)type->property_count * sizeof(iron_runtime_property_t *));

    for (property_index = 0; property_index < type->property_count; property_index++) {
        iron_u32 metadata_index;

        metadata_index = property_start + property_index;
        if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PROPERTY_PTR) != 0) {
            iron_property_ptr_row_t pointer_row;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_PTR, metadata_index), &pointer_row))) {
                iron_free(assembly->allocator, type->properties, (iron_size)type->property_count * sizeof(iron_runtime_property_t *));
                type->properties = NULL;
                type->property_count = 0;
                return IRON_FALSE;
            }
            metadata_index = pointer_row.property;
        }

        type->properties[property_index] = iron_property_resolve_token(type->module, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY, metadata_index));
        if (!type->properties[property_index]) {
            iron_free(assembly->allocator, type->properties, (iron_size)type->property_count * sizeof(iron_runtime_property_t *));
            type->properties = NULL;
            type->property_count = 0;
            return IRON_FALSE;
        }
        type->properties[property_index]->declaring_type = type;
    }

    return IRON_TRUE;
}

static iron_bool load_type_events(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 event_map_count;
    iron_u32 event_map_index;
    iron_u32 event_start;
    iron_u32 event_end;
    iron_u32 event_index;

    if (!type || !type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return IRON_FALSE;
    }

    assembly = type->module->assembly;
    event_map_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_MAP);
    event_start = 0;
    event_end = 0;
    for (event_map_index = 1; event_map_index <= event_map_count; event_map_index++) {
        iron_event_map_row_t map;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_MAP, event_map_index), &map)) ||
            map.parent != IRON_TOKEN_INDEX(type->token)) {
            continue;
        }

        event_start = map.event_list;
        if (event_map_index < event_map_count) {
            iron_event_map_row_t next_map;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_MAP, event_map_index + 1), &next_map))) {
                return IRON_FALSE;
            }
            event_end = next_map.event_list;
        } else {
            iron_u32 event_pointer_count;

            event_pointer_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_PTR);
            event_end = (event_pointer_count != 0 ? event_pointer_count : iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT)) + 1;
        }
        break;
    }

    if (event_start == 0 || event_end <= event_start) {
        return IRON_TRUE;
    }

    type->event_count = event_end - event_start;
    type->events = (iron_runtime_event_t **)iron_alloc(assembly->allocator, (iron_size)type->event_count * sizeof(iron_runtime_event_t *));
    if (!type->events) {
        type->event_count = 0;
        return IRON_FALSE;
    }
    memset(type->events, 0, (iron_size)type->event_count * sizeof(iron_runtime_event_t *));

    for (event_index = 0; event_index < type->event_count; event_index++) {
        iron_u32 metadata_index;

        metadata_index = event_start + event_index;
        if (iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EVENT_PTR) != 0) {
            iron_event_ptr_row_t pointer_row;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_PTR, metadata_index), &pointer_row))) {
                iron_free(assembly->allocator, type->events, (iron_size)type->event_count * sizeof(iron_runtime_event_t *));
                type->events = NULL;
                type->event_count = 0;
                return IRON_FALSE;
            }
            metadata_index = pointer_row.event;
        }

        type->events[event_index] = iron_event_resolve_token(type->module, IRON_MAKE_TOKEN(IRON_TABLE_EVENT, metadata_index));
        if (!type->events[event_index]) {
            iron_free(assembly->allocator, type->events, (iron_size)type->event_count * sizeof(iron_runtime_event_t *));
            type->events = NULL;
            type->event_count = 0;
            return IRON_FALSE;
        }
        type->events[event_index]->declaring_type = type;
    }

    return IRON_TRUE;
}

/* Whether type is reached from start by following base types (link_declaring false) or declaring types (true).
 * Inheritance cycles are invalid (II.9.1), and so is a type nested in itself. The chains of loaded types are acyclic,
 * because each type checks this before it links itself in. */
static iron_bool type_chain_contains(const iron_runtime_type_t *start, const iron_runtime_type_t *type, iron_bool link_declaring)
{
    const iron_runtime_type_t *current;

    for (current = start; current; current = link_declaring ? current->declaring_type : current->base_type) {
        if (current == type) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Whether the chain of TypeRef resolution scopes from scope ends in a row of another table. A chain longer than the
 * TypeRef table revisits a row, so it is a cycle. */
static iron_bool type_ref_scope_chain_ends(const iron_metadata_t *metadata, iron_token_t scope)
{
    iron_u32 row_count;
    iron_u32 steps;

    row_count = iron_metadata_table_rows(metadata, IRON_TABLE_TYPE_REF);
    for (steps = 0; IRON_TOKEN_TABLE(scope) == IRON_TABLE_TYPE_REF; steps++) {
        iron_type_ref_row_t row;

        if (steps >= row_count || !IRON_RESULT_OK(iron_metadata_read_row(metadata, scope, &row))) {
            return IRON_FALSE;
        }
        scope = iron_metadata_decode_coded(metadata, IRON_CODED_RESOLUTION_SCOPE, row.resolution_scope);
    }
    return IRON_TRUE;
}

/* Fails the load of type, which closed a cycle, and of every type of its assembly that already linked to it as base or
 * enclosing type while it loaded. The links are cut, so no walk of a chain meets the cycle. */
static void abandon_cyclic_type(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 index;

    type->base_type = NULL;
    type->declaring_type = NULL;
    type->load_level = IRON_LOAD_FAILED;
    assembly = type->module ? type->module->assembly : NULL;
    if (!assembly || !assembly->types) {
        return;
    }
    for (index = 0; index < assembly->type_count; index++) {
        iron_runtime_type_t *dependent = &assembly->types[index];

        if (dependent != type && dependent->load_level != IRON_LOAD_NONE && dependent->load_level != IRON_LOAD_FAILED &&
            (dependent->base_type == type || dependent->declaring_type == type)) {
            abandon_cyclic_type(dependent);
        }
    }
}

static iron_bool load_type_declaring_type(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 row_count;
    iron_u32 row_index;

    if (!type || !type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return IRON_FALSE;
    }

    assembly = type->module->assembly;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_NESTED_CLASS, IRON_TOKEN_INDEX(type->token), &row_index, &row_count);
    for (; row_index < row_count; row_index++) {
        iron_nested_class_row_t row;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, row_index), &row))) {
            return IRON_FALSE;
        }
        if (row.nested_class == IRON_TOKEN_INDEX(type->token)) {
            iron_runtime_type_t *declaring_type;

            declaring_type = iron_type_resolve_token(type->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row.enclosing_class));
            if (!declaring_type) {
                return IRON_FALSE;
            }
            if (type_chain_contains(declaring_type, type, IRON_TRUE)) {
                abandon_cyclic_type(type);
                return IRON_FALSE;
            }
            type->declaring_type = declaring_type;
            return IRON_TRUE;
        }
    }

    return IRON_TRUE;
}

static iron_bool load_type_nested_types(iron_runtime_type_t *type)
{
    iron_assembly_t *assembly;
    iron_u32 row_count;
    iron_u32 row_index;
    iron_u32 nested_count;
    iron_u32 nested_index;

    if (!type || !type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return IRON_FALSE;
    }

    assembly = type->module->assembly;
    row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_NESTED_CLASS);
    nested_count = 0;
    for (row_index = 1; row_index <= row_count; row_index++) {
        iron_nested_class_row_t row;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, row_index), &row))) {
            return IRON_FALSE;
        }
        if (row.enclosing_class == IRON_TOKEN_INDEX(type->token)) {
            nested_count++;
        }
    }

    if (nested_count == 0) {
        return IRON_TRUE;
    }

    type->nested_type_count = nested_count;
    type->nested_types = (iron_runtime_type_t **)iron_alloc(assembly->allocator, (iron_size)nested_count * sizeof(iron_runtime_type_t *));
    if (!type->nested_types) {
        type->nested_type_count = 0;
        return IRON_FALSE;
    }
    memset(type->nested_types, 0, (iron_size)nested_count * sizeof(iron_runtime_type_t *));

    nested_index = 0;
    for (row_index = 1; row_index <= row_count; row_index++) {
        iron_nested_class_row_t row;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, row_index), &row))) {
            iron_free(assembly->allocator, type->nested_types, (iron_size)type->nested_type_count * sizeof(iron_runtime_type_t *));
            type->nested_types = NULL;
            type->nested_type_count = 0;
            return IRON_FALSE;
        }
        if (row.enclosing_class != IRON_TOKEN_INDEX(type->token)) {
            continue;
        }

        type->nested_types[nested_index] = iron_type_resolve_token(type->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row.nested_class));
        if (!type->nested_types[nested_index]) {
            iron_free(assembly->allocator, type->nested_types, (iron_size)type->nested_type_count * sizeof(iron_runtime_type_t *));
            type->nested_types = NULL;
            type->nested_type_count = 0;
            return IRON_FALSE;
        }
        nested_index++;
    }
    return IRON_TRUE;
}

/* Resolves a TypeRef by name and scope (II.22.38). */
static iron_runtime_type_t *resolve_type_ref_uncached(iron_module_t *module, iron_token_t token)
{
    iron_assembly_t *assembly = module->assembly;
    iron_type_ref_row_t type_ref;
    iron_result_t res;
    const char *type_name;
    const char *type_ns;
    iron_token_t resolution_scope;

    res = iron_metadata_read_row(&assembly->metadata, token, &type_ref);
    if (!IRON_RESULT_OK(res)) return NULL;

    type_name = iron_metadata_get_string(&assembly->metadata, type_ref.name);
    type_ns = iron_metadata_get_string(&assembly->metadata, type_ref.namespace_);
    resolution_scope = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_RESOLUTION_SCOPE, type_ref.resolution_scope);

    if (IRON_TOKEN_TABLE(resolution_scope) == IRON_TABLE_TYPE_REF) {
        iron_runtime_type_t *enclosing_type;
        iron_runtime_type_t *enclosing_definition;
        iron_assembly_t *definition_assembly;
        iron_u32 nested_row_count;
        iron_u32 nested_row_index;

        if (!type_ref_scope_chain_ends(&assembly->metadata, resolution_scope)) {
            return NULL;
        }
        enclosing_type = iron_type_resolve_token(module, resolution_scope);
        enclosing_definition = enclosing_type && enclosing_type->generic_definition ? enclosing_type->generic_definition : enclosing_type;
        if (!enclosing_definition || !enclosing_definition->module || !enclosing_definition->module->assembly ||
            IRON_TOKEN_TABLE(enclosing_definition->token) != IRON_TABLE_TYPE_DEF) {
            return NULL;
        }

        definition_assembly = enclosing_definition->module->assembly;
        nested_row_count = iron_metadata_table_rows(&definition_assembly->metadata, IRON_TABLE_NESTED_CLASS);
        for (nested_row_index = 1; nested_row_index <= nested_row_count; nested_row_index++) {
            iron_nested_class_row_t nested_row;
            iron_runtime_type_t *nested_type;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&definition_assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, nested_row_index), &nested_row)) ||
                nested_row.enclosing_class != IRON_TOKEN_INDEX(enclosing_definition->token)) {
                continue;
            }

            nested_type = iron_type_resolve_token(definition_assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, nested_row.nested_class));
            if (nested_type && nested_type->name && type_name && strcmp(nested_type->name, type_name) == 0) {
                return nested_type;
            }
        }

        return NULL;
    }

    /* Search in every loaded assembly, including the defining corlib. */
    {
        iron_u32 assembly_index;

        for (assembly_index = 0; assembly_index < assembly->domain->assembly_count; assembly_index++) {
            iron_runtime_type_t *resolved;

            resolved = iron_assembly_find_type(assembly->domain->assemblies[assembly_index], type_ns, type_name);
            if (resolved) {
                return resolved;
            }
        }
    }

    return NULL;
}

/* A TypeRef names the same type every time, so its resolution is cached per row (under the execution lock). */
static iron_runtime_type_t *resolve_type_ref(iron_module_t *module, iron_token_t token)
{
    iron_assembly_t *assembly = module->assembly;
    iron_u32 row = IRON_TOKEN_INDEX(token);
    iron_u32 row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_REF);
    iron_runtime_type_t *type;

    if (row == 0 || row > row_count) {
        return NULL;
    }
    if (!assembly->type_ref_cache) {
        assembly->type_ref_cache = (iron_runtime_type_t **)iron_alloc(assembly->allocator, (iron_size)row_count * sizeof(iron_runtime_type_t *));
        if (assembly->type_ref_cache) {
            memset(assembly->type_ref_cache, 0, (iron_size)row_count * sizeof(iron_runtime_type_t *));
            assembly->type_ref_cache_count = row_count;
        }
    }
    if (assembly->type_ref_cache && assembly->type_ref_cache[row - 1]) {
        return assembly->type_ref_cache[row - 1];
    }
    type = resolve_type_ref_uncached(module, token);
    if (type && assembly->type_ref_cache) {
        assembly->type_ref_cache[row - 1] = type;
    }
    return type;
}

/* The row range [start, end) a TypeDef owns in the Field or MethodDef table: its list column up to the next TypeDef's
 * (II.22.37). */
static void type_member_range(iron_assembly_t *assembly, iron_token_t token, iron_u32 start, iron_table_id_t table, iron_u32 *end)
{
    iron_u32 row_index = IRON_TOKEN_INDEX(token);
    iron_type_def_row_t next_type;

    *end = iron_metadata_table_rows(&assembly->metadata, table) + 1;
    if (row_index < iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF) &&
        IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row_index + 1), &next_type))) {
        *end = table == IRON_TABLE_FIELD ? next_type.field_list : next_type.method_list;
    }
    if (*end < start) {
        *end = start;
    }
}

static iron_bool load_type_identity(iron_module_t *module, iron_runtime_type_t *type, iron_token_t token, iron_type_def_row_t *type_def)
{
    iron_assembly_t *assembly = module->assembly;
    iron_string_builder_t builder;

    if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, token, type_def))) {
        return IRON_FALSE;
    }
    type->token = token;
    type->module = module;
    type->name = iron_metadata_get_string(&assembly->metadata, type_def->name);
    type->namespace_ = iron_metadata_get_string(&assembly->metadata, type_def->namespace_);
    type->attrs = type_def->flags;
    /* II.22.37: Name indexes a non-empty string. */
    if (!type->name || type->name[0] == '\0' || !IRON_RESULT_OK(load_type_generic_metadata(type)) || !load_type_declaring_type(type)) {
        return IRON_FALSE;
    }

    if (type->declaring_type) {
        if (!type->namespace_ || type->namespace_[0] == '\0') {
            type->namespace_ = type->declaring_type->namespace_;
        }
        iron_sb_init(&builder, assembly->domain->allocator, 64);
        iron_sb_append_cstr(&builder, type->declaring_type->full_name ? type->declaring_type->full_name : type->declaring_type->name);
        iron_sb_append_char(&builder, '+');
        iron_sb_append_cstr(&builder, type->name);
    } else if (type->namespace_ && type->namespace_[0] != '\0') {
        iron_sb_init(&builder, assembly->domain->allocator, 64);
        iron_sb_append_cstr(&builder, type->namespace_);
        iron_sb_append_char(&builder, '.');
        iron_sb_append_cstr(&builder, type->name);
    } else {
        type->full_name = type->name;
        iron_well_known_type_recognize(type);
        return IRON_TRUE;
    }
    type->full_name = iron_sb_failed(&builder) ? NULL : iron_intern_cstr(&assembly->domain->interner, builder.data);
    iron_sb_destroy(&builder);
    if (!type->full_name) {
        return IRON_FALSE;
    }
    iron_well_known_type_recognize(type);
    return IRON_TRUE;
}

/* The base type, kind and interfaces. A base that is a generic instantiation (class IntList : List<int>) is a TypeSpec,
 * resolved over the type's own generic parameters (class E<U> : Gen<U[]>). A base that does not resolve fails the load
 * (II.22.37), and so does one that closes an inheritance cycle (II.9.1). */
static iron_bool load_type_hierarchy(iron_module_t *module, iron_runtime_type_t *type, const iron_type_def_row_t *type_def)
{
    iron_assembly_t *assembly = module->assembly;

    type->kind = (type->attrs & IRON_TYPE_CLASS_SEMANTICS_MASK) == IRON_TYPE_ATTR_INTERFACE ? IRON_KIND_INTERFACE : IRON_KIND_CLASS;
    if (type_def->extends != 0) {
        iron_token_t base_token;

        base_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, type_def->extends);
        if (IRON_TOKEN_TABLE(base_token) == IRON_TABLE_TYPE_SPEC) {
            type->base_type = iron_type_spec_resolve(assembly, base_token, type->generic_params, type->generic_param_count);
        } else {
            type->base_type = iron_type_resolve_token(module, base_token);
        }
        if (!type->base_type) {
            return IRON_FALSE;
        }
        if (type_chain_contains(type->base_type, type, IRON_FALSE)) {
            abandon_cyclic_type(type);
            return IRON_FALSE;
        }
    }
    configure_metadata_type_kind(type);
    return load_type_interfaces(type);
}

static iron_bool load_type_fields(iron_module_t *module, iron_runtime_type_t *type, const iron_type_def_row_t *type_def)
{
    iron_assembly_t *assembly = module->assembly;
    iron_u32 field_end;
    iron_u32 field_index;

    type_member_range(assembly, type->token, type_def->field_list, IRON_TABLE_FIELD, &field_end);
    type->field_count = field_end - type_def->field_list;
    if (type->field_count == 0) {
        return IRON_TRUE;
    }
    type->fields = (iron_runtime_field_t **)iron_alloc(assembly->allocator, type->field_count * sizeof(iron_runtime_field_t *));
    if (!type->fields) {
        type->field_count = 0;
        return IRON_FALSE;
    }
    memset(type->fields, 0, type->field_count * sizeof(iron_runtime_field_t *));
    for (field_index = 0; field_index < type->field_count; field_index++) {
        type->fields[field_index] = iron_field_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_FIELD, type_def->field_list + field_index));
        if (!type->fields[field_index]) {
            return IRON_FALSE;
        }
        type->fields[field_index]->declaring_type = type;
    }
    return IRON_TRUE;
}

static iron_bool load_type_methods(iron_module_t *module, iron_runtime_type_t *type, const iron_type_def_row_t *type_def)
{
    iron_assembly_t *assembly = module->assembly;
    iron_u32 method_end;
    iron_u32 method_index;

    type_member_range(assembly, type->token, type_def->method_list, IRON_TABLE_METHOD_DEF, &method_end);
    type->method_count = method_end - type_def->method_list;
    if (type->method_count == 0) {
        return IRON_TRUE;
    }
    type->methods = (iron_runtime_method_t **)iron_alloc(assembly->allocator, type->method_count * sizeof(iron_runtime_method_t *));
    if (!type->methods) {
        type->method_count = 0;
        return IRON_FALSE;
    }
    memset(type->methods, 0, type->method_count * sizeof(iron_runtime_method_t *));
    for (method_index = 0; method_index < type->method_count; method_index++) {
        iron_runtime_method_t *method;

        method = iron_resolve_method_token(assembly, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, type_def->method_list + method_index));
        type->methods[method_index] = method;
        if (!method) {
            continue;
        }
        method->declaring_type = type;
        if (method->name && strcmp(method->name, ".cctor") == 0) {
            method->kind = IRON_METHOD_STATIC_CONSTRUCTOR;
            type->type_initializer = method;
        } else if (method->name && strcmp(method->name, ".ctor") == 0) {
            method->kind = IRON_METHOD_CONSTRUCTOR;
        }
    }
    return IRON_TRUE;
}

/* Loads a TypeDef level by level (iron_load_level_t). A type named again while it loads, from a field, a signature or
 * a constraint, is returned at the level it has reached; a failure at any level is latched by the caller. */
static iron_bool load_type_definition(iron_module_t *module, iron_runtime_type_t *type, iron_token_t token)
{
    iron_assembly_t *assembly = module->assembly;
    iron_type_def_row_t type_def;

    type->loading = IRON_TRUE;
    if (!load_type_identity(module, type, token, &type_def)) {
        return IRON_FALSE;
    }
    type->load_level = IRON_LOAD_IDENTITY;

    if (!load_type_hierarchy(module, type, &type_def) || type->load_level == IRON_LOAD_FAILED) {
        return IRON_FALSE;
    }
    type->load_level = IRON_LOAD_HIERARCHY;

    if (!load_type_fields(module, type, &type_def) || type->load_level == IRON_LOAD_FAILED) {
        return IRON_FALSE;
    }
    type->alignment = 1;
    iron_well_known_type_configure(type);
    if (iron_type_is_well_known(type, IRON_WELL_KNOWN_ARRAY)) {
        adopt_array_base(assembly->domain, type);
    }
    load_type_layout_metadata(type);
    if (type->kind == IRON_KIND_ENUM) {
        iron_u32 field_index;

        for (field_index = 0; field_index < type->field_count; field_index++) {
            iron_runtime_field_t *field = type->fields[field_index];

            if ((field->attrs & IRON_FIELD_STATIC) == 0 && field->field_type) {
                type->element_type = field->field_type->element_type;
                break;
            }
        }
    }
    if (!IRON_RESULT_OK(iron_type_compute_layout(type)) || !load_type_methods(module, type, &type_def) || !load_type_properties(type) ||
        !load_type_events(type) || !load_type_nested_types(type) || type->load_level == IRON_LOAD_FAILED) {
        return IRON_FALSE;
    }
    type->load_level = IRON_LOAD_COMPLETE;
    type->loading = IRON_FALSE;
    return IRON_TRUE;
}

iron_runtime_type_t *iron_type_resolve_token(iron_module_t *module,
                                             iron_token_t token)
{
    iron_u32 table_id;
    iron_u32 row_index;
    iron_assembly_t *assembly;

    if (!module || !module->assembly) return NULL;

    assembly = module->assembly;
    table_id = IRON_TOKEN_TABLE(token);
    row_index = IRON_TOKEN_INDEX(token);

    if (row_index == 0) return NULL;

    if (table_id == IRON_TABLE_TYPE_DEF) {
        /* TypeDef - type defined in this assembly */
        iron_runtime_type_t *type;
        iron_u32 type_count;

        row_index--; /* Convert to 0-based */
        type_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF);
        if (row_index >= type_count) return NULL;

        /* Allocate types array if needed */
        if (!assembly->types) {
            iron_u32 descriptor_index;

            assembly->types = (iron_runtime_type_t *)iron_alloc(
                assembly->domain->allocator,
                type_count * sizeof(iron_runtime_type_t));
            if (!assembly->types) return NULL;
            memset(assembly->types, 0, type_count * sizeof(iron_runtime_type_t));
            assembly->type_count = type_count;

            for (descriptor_index = 0; descriptor_index < type_count; descriptor_index++) {
                if (!iron_domain_register_descriptor(assembly->domain, &assembly->types[descriptor_index])) {
                    while (descriptor_index != 0) {
                        descriptor_index--;
                        iron_domain_unregister_descriptor(assembly->domain, &assembly->types[descriptor_index]);
                    }
                    iron_free(assembly->domain->allocator, assembly->types, type_count * sizeof(iron_runtime_type_t));
                    assembly->types = NULL;
                    assembly->type_count = 0;
                    return NULL;
                }
            }

            assembly->module->types = (iron_runtime_type_t **)iron_alloc(assembly->domain->allocator, type_count * sizeof(iron_runtime_type_t *));
            if (!assembly->module->types) {
                for (descriptor_index = 0; descriptor_index < type_count; descriptor_index++) {
                    iron_domain_unregister_descriptor(assembly->domain, &assembly->types[descriptor_index]);
                }
                iron_free(assembly->domain->allocator, assembly->types, type_count * sizeof(iron_runtime_type_t));
                assembly->types = NULL;
                assembly->type_count = 0;
                return NULL;
            }

            memset(assembly->module->types, 0, type_count * sizeof(iron_runtime_type_t *));
            assembly->module->type_count = type_count;
        }

        type = &assembly->types[row_index];
        assembly->module->types[row_index] = type;

        if (type->load_level == IRON_LOAD_FAILED) {
            return NULL;
        }
        if (type->load_level == IRON_LOAD_COMPLETE || type->loading) {
            return type;
        }
        if (!load_type_definition(module, type, token)) {
            type->load_level = IRON_LOAD_FAILED;
            type->loading = IRON_FALSE;
            return NULL;
        }
        return type;
    }
    else if (table_id == IRON_TABLE_TYPE_REF) {
        return resolve_type_ref(module, token);
    }

    return NULL;
}
