/*
 * IronNet CLR Interpreter
 * type_relations.c - Assignability, variance, Nullable<T> and reference classification
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

iron_bool iron_type_is_managed_reference(const iron_runtime_type_t *type)
{
    if (!type) {
        return IRON_FALSE;
    }

    if (type->kind == IRON_KIND_CLASS || type->kind == IRON_KIND_INTERFACE || type->kind == IRON_KIND_DELEGATE || type->kind == IRON_KIND_ARRAY) {
        return IRON_TRUE;
    }

    return type->element_type == IRON_TYPE_CLASS || type->element_type == IRON_TYPE_OBJECT || type->element_type == IRON_TYPE_STRING ||
           type->element_type == IRON_TYPE_ARRAY || type->element_type == IRON_TYPE_SZARRAY;
}

static iron_u16 generic_parameter_flags(iron_runtime_type_t *definition, iron_u32 parameter_index)
{
    if (!definition || parameter_index >= definition->generic_param_count || !definition->generic_params || !definition->generic_params[parameter_index]) {
        return 0;
    }

    return (iron_u16)definition->generic_params[parameter_index]->attrs;
}

static iron_bool generic_instance_is_assignable_to(iron_runtime_type_t *source, iron_runtime_type_t *target)
{
    iron_runtime_type_t *definition;
    iron_u32 argument_index;

    if (!source || !target || !source->generic_definition || source->generic_definition != target->generic_definition ||
        source->generic_arg_count != target->generic_arg_count) {
        return IRON_FALSE;
    }

    /* I.8.7, II.9.11: equal arguments always match; different ones only through a variant parameter, and only when both
     * are reference types (IEnumerable<string> is an IEnumerable<object>; IEnumerable<int> is not). */
    definition = source->generic_definition;
    for (argument_index = 0; argument_index < source->generic_arg_count; argument_index++) {
        iron_runtime_type_t *source_argument = source->generic_args[argument_index];
        iron_runtime_type_t *target_argument = target->generic_args[argument_index];
        iron_u16 variance;

        if (source_argument == target_argument) {
            continue;
        }
        variance = generic_parameter_flags(definition, argument_index) & IRON_GPARAM_VARIANCE_MASK;
        if (!iron_type_is_managed_reference(source_argument) || !iron_type_is_managed_reference(target_argument)) {
            return IRON_FALSE;
        }
        if (variance == IRON_GPARAM_COVARIANT) {
            if (!iron_type_is_assignable_to(source_argument, target_argument)) {
                return IRON_FALSE;
            }
        } else if (variance == IRON_GPARAM_CONTRAVARIANT) {
            if (!iron_type_is_assignable_to(target_argument, source_argument)) {
                return IRON_FALSE;
            }
        } else {
            return IRON_FALSE;
        }
    }

    return IRON_TRUE;
}

iron_bool iron_type_is_array_generic_interface(const iron_runtime_type_t *definition)
{
    return iron_type_is_well_known(definition, IRON_WELL_KNOWN_IENUMERABLE_T) ||
           iron_type_is_well_known(definition, IRON_WELL_KNOWN_IREADONLY_COLLECTION_T) ||
           iron_type_is_well_known(definition, IRON_WELL_KNOWN_IREADONLY_LIST_T) ||
           iron_type_is_well_known(definition, IRON_WELL_KNOWN_ICOLLECTION_T) ||
           iron_type_is_well_known(definition, IRON_WELL_KNOWN_ILIST_T);
}

/* The reduced type of a value type with a primitive underlying type (I.8.7): signed and unsigned integers of one size,
 * and enums over them, share one; IRON_TYPE_END for any other type. */
static iron_element_type_t reduced_element_type(const iron_runtime_type_t *type)
{
    if (type->kind != IRON_KIND_VALUETYPE && type->kind != IRON_KIND_ENUM) {
        return IRON_TYPE_END;
    }
    switch (type->element_type) {
        case IRON_TYPE_I1:
        case IRON_TYPE_U1:
            return IRON_TYPE_I1;
        case IRON_TYPE_I2:
        case IRON_TYPE_U2:
            return IRON_TYPE_I2;
        case IRON_TYPE_I4:
        case IRON_TYPE_U4:
            return IRON_TYPE_I4;
        case IRON_TYPE_I8:
        case IRON_TYPE_U8:
            return IRON_TYPE_I8;
        case IRON_TYPE_I:
        case IRON_TYPE_U:
            return IRON_TYPE_I;
        default:
            return IRON_TYPE_END;
    }
}

/* I.8.7.1 array-element-compatible-with: the element types are compatible (identical, or reference types that convert),
 * or their underlying types have the same reduced type (int and uint, an enum and its underlying type). */
static iron_bool array_element_compatible(iron_runtime_type_t *source, iron_runtime_type_t *target)
{
    iron_element_type_t reduced;

    if (source == target) {
        return IRON_TRUE;
    }
    if (iron_type_is_managed_reference(source) && iron_type_is_managed_reference(target)) {
        return iron_type_is_assignable_to(source, target);
    }
    reduced = reduced_element_type(source);
    return reduced != IRON_TYPE_END && reduced == reduced_element_type(target);
}

/* I.8.7.1 rules 5 to 7: a vector converts to a vector, an array to an array of its rank, and a vector to IList<W> (and
 * the interfaces IList<W> extends), when their elements are array-element-compatible. The array bridges check stores
 * against the actual element type (ArrayTypeMismatchException). */
static iron_bool array_type_is_assignable_to(iron_runtime_type_t *source, iron_runtime_type_t *target)
{
    if (!source || !target || source->kind != IRON_KIND_ARRAY || !source->element) {
        return IRON_FALSE;
    }
    if (target->kind != IRON_KIND_ARRAY) {
        return source->element_type == IRON_TYPE_SZARRAY && target->generic_arg_count == 1 && target->generic_args && target->generic_args[0] &&
               iron_type_is_array_generic_interface(target->generic_definition) && array_element_compatible(source->element, target->generic_args[0]);
    }
    return source->array_rank == target->array_rank && source->element_type == target->element_type && target->element &&
           array_element_compatible(source->element, target->element);
}

iron_runtime_type_t *iron_type_nullable_argument(const iron_runtime_type_t *type)
{
    if (!type || !iron_type_is_well_known(type->generic_definition, IRON_WELL_KNOWN_NULLABLE) || type->generic_arg_count != 1 || !type->generic_args) {
        return NULL;
    }

    return type->generic_args[0];
}

iron_bool iron_type_nullable_layout(iron_runtime_type_t *type, iron_u32 *has_value_offset, iron_u32 *value_offset)
{
    iron_runtime_type_t *argument;
    iron_u32 index;
    iron_bool found_flag;
    iron_bool found_value;
    iron_size value_size;

    argument = iron_type_nullable_argument(type);
    if (!argument || !has_value_offset || !value_offset) {
        return IRON_FALSE;
    }

    found_flag = IRON_FALSE;
    found_value = IRON_FALSE;
    value_size = iron_type_storage_size(argument);
    for (index = 0; index < type->field_count; index++) {
        iron_runtime_field_t *field;

        field = type->fields[index];
        if (!field || !field->name || (field->attrs & IRON_FIELD_STATIC) != 0) {
            continue;
        }
        if (strcmp(field->name, "_hasValue") == 0 && field->offset < type->instance_size) {
            *has_value_offset = field->offset;
            found_flag = IRON_TRUE;
        } else if (strcmp(field->name, "_value") == 0 && field->offset <= type->instance_size && value_size <= type->instance_size - field->offset) {
            *value_offset = field->offset;
            found_value = IRON_TRUE;
        }
    }

    return found_flag && found_value;
}

iron_bool iron_type_is_assignable_to(iron_runtime_type_t *source, iron_runtime_type_t *target)
{
    iron_runtime_type_t *current;

    if (!source || !target) {
        return IRON_FALSE;
    }

    if (source == target || source == iron_type_nullable_argument(target) || source->generic_definition == target || array_type_is_assignable_to(source, target)) {
        return IRON_TRUE;
    }

    if (generic_instance_is_assignable_to(source, target)) {
        return IRON_TRUE;
    }

    for (current = source->base_type; current; current = current->base_type) {
        if (current == target || current->generic_definition == target || generic_instance_is_assignable_to(current, target)) {
            return IRON_TRUE;
        }
    }

    for (current = source; current; current = current->base_type) {
        iron_u32 interface_index;

        for (interface_index = 0; interface_index < current->interface_count; interface_index++) {
            iron_runtime_type_t *interface_type;

            interface_type = current->interfaces[interface_index];
            if (interface_type && (interface_type == target || interface_type->generic_definition == target || generic_instance_is_assignable_to(interface_type, target) ||
                                   iron_type_is_assignable_to(interface_type, target))) {
                return IRON_TRUE;
            }
        }
    }

    return IRON_FALSE;
}
