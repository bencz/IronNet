/*
 * IronNet CLR Interpreter
 * generics.c - Generic parameters, constraint validation and instantiation of types and methods
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

void iron_generic_parameters_free(iron_allocator_t *allocator, iron_runtime_type_t **parameters, iron_u32 parameter_count)
{
    iron_u32 parameter_index;

    if (!allocator || !parameters) {
        return;
    }

    for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
        if (parameters[parameter_index]) {
            iron_domain_t *domain;

            domain = parameters[parameter_index]->module && parameters[parameter_index]->module->assembly ? parameters[parameter_index]->module->assembly->domain : NULL;
            iron_domain_unregister_descriptor(domain, parameters[parameter_index]);
            iron_free(allocator, parameters[parameter_index], sizeof(iron_runtime_type_t));
        }
    }
    iron_free(allocator, parameters, (iron_size)parameter_count * sizeof(iron_runtime_type_t *));
}

static iron_bool generic_argument_is_reference_type(const iron_runtime_type_t *argument)
{
    if (argument->kind == IRON_KIND_GENERIC_PARAM) {
        return (argument->attrs & IRON_GPARAM_REFERENCE_TYPE) != 0;
    }
    return iron_type_is_managed_reference(argument);
}

static iron_bool generic_argument_is_non_nullable_value_type(const iron_runtime_type_t *argument)
{
    const iron_runtime_type_t *definition;

    if (argument->kind == IRON_KIND_GENERIC_PARAM) {
        return (argument->attrs & IRON_GPARAM_NOT_NULLABLE_VALUE) != 0;
    }
    if (argument->kind != IRON_KIND_VALUETYPE && argument->kind != IRON_KIND_ENUM) {
        return IRON_FALSE;
    }

    definition = argument->generic_definition ? argument->generic_definition : argument;
    return !iron_type_is_well_known(definition, IRON_WELL_KNOWN_NULLABLE);
}

static iron_result_t generic_argument_has_default_constructor(iron_runtime_type_t *argument, iron_bool *has_constructor)
{
    iron_u32 method_index;

    *has_constructor = IRON_FALSE;
    if (argument->kind == IRON_KIND_GENERIC_PARAM) {
        *has_constructor = (argument->attrs & (IRON_GPARAM_NOT_NULLABLE_VALUE | IRON_GPARAM_DEFAULT_CTOR)) != 0;
        return IRON_SUCCESS;
    }
    if (argument->kind == IRON_KIND_VALUETYPE || argument->kind == IRON_KIND_ENUM) {
        *has_constructor = IRON_TRUE;
        return IRON_SUCCESS;
    }
    if ((argument->attrs & IRON_TYPE_ABSTRACT) != 0 || argument->kind == IRON_KIND_INTERFACE) {
        return IRON_SUCCESS;
    }

    for (method_index = 0; method_index < argument->method_count; method_index++) {
        iron_runtime_method_t *constructor;
        iron_result_t result;

        constructor = argument->methods[method_index];
        if (!constructor || !constructor->name || strcmp(constructor->name, ".ctor") != 0 || (constructor->attrs & IRON_METHOD_ACCESS_MASK) != IRON_METHOD_PUBLIC || (constructor->attrs & IRON_METHOD_STATIC) != 0) {
            continue;
        }

        result = iron_method_load_signature(constructor);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
        if (constructor->param_count == 0) {
            *has_constructor = IRON_TRUE;
            return IRON_SUCCESS;
        }
    }

    return IRON_SUCCESS;
}

static iron_result_t generic_parameter_satisfies_explicit_constraint(iron_runtime_type_t *parameter,
                                                                      iron_runtime_type_t *required_constraint,
                                                                      iron_u32 depth,
                                                                      iron_bool *satisfies_constraint)
{
    iron_runtime_type_t **constraints;
    iron_u32 constraint_count;
    iron_u32 constraint_index;
    iron_result_t result;

    *satisfies_constraint = IRON_FALSE;
    if (depth >= 32) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Generic parameter constraints contain an excessive recursive chain");
    }

    constraints = NULL;
    constraint_count = 0;
    result = iron_generic_parameter_get_constraints(parameter, parameter->module->assembly->allocator, &constraints, &constraint_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    for (constraint_index = 0; constraint_index < constraint_count; constraint_index++) {
        iron_runtime_type_t *candidate;

        candidate = constraints[constraint_index];
        if (candidate == required_constraint || iron_type_is_assignable_to(candidate, required_constraint)) {
            *satisfies_constraint = IRON_TRUE;
            break;
        }
        if (candidate->kind == IRON_KIND_GENERIC_PARAM) {
            result = generic_parameter_satisfies_explicit_constraint(candidate, required_constraint, depth + 1, satisfies_constraint);
            if (!IRON_RESULT_OK(result) || *satisfies_constraint) {
                break;
            }
        }
    }

    if (constraints) {
        iron_free(parameter->module->assembly->allocator, constraints, (iron_size)constraint_count * sizeof(iron_runtime_type_t *));
    }
    return result;
}

static iron_result_t validate_generic_argument_set(iron_assembly_t *assembly,
                                                   iron_runtime_type_t **parameters,
                                                   iron_u32 parameter_count,
                                                   iron_runtime_type_t **arguments,
                                                   iron_u32 argument_count,
                                                   iron_runtime_type_t **type_context,
                                                   iron_u32 type_context_count,
                                                   iron_runtime_type_t **method_context,
                                                   iron_u32 method_context_count)
{
    iron_u32 parameter_index;

    if (!assembly || !parameters || !arguments || parameter_count == 0 || parameter_count != argument_count) {
        return IRON_ERROR(IRON_ERR_INVALID_GENERIC_ARGS, "Generic argument count does not match the definition");
    }

    for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
        iron_runtime_type_t *parameter;
        iron_runtime_type_t *argument;
        iron_u32 constraint_row_count;
        iron_u32 constraint_row_index;

        parameter = parameters[parameter_index];
        argument = arguments[parameter_index];
        if (!parameter || !argument || argument->element_type == IRON_TYPE_VOID || argument->kind == IRON_KIND_POINTER || argument->kind == IRON_KIND_BYREF) {
            return IRON_ERROR(IRON_ERR_INVALID_GENERIC_ARGS, "A generic argument is not a valid constructed type argument");
        }
        if ((parameter->attrs & IRON_GPARAM_REFERENCE_TYPE) != 0 && !generic_argument_is_reference_type(argument)) {
            return IRON_ERROR(IRON_ERR_CONSTRAINT_VIOLATION, "A generic argument does not satisfy the reference-type constraint");
        }
        if ((parameter->attrs & IRON_GPARAM_NOT_NULLABLE_VALUE) != 0 && !generic_argument_is_non_nullable_value_type(argument)) {
            return IRON_ERROR(IRON_ERR_CONSTRAINT_VIOLATION, "A generic argument does not satisfy the non-nullable value-type constraint");
        }
        if ((parameter->attrs & IRON_GPARAM_DEFAULT_CTOR) != 0) {
            iron_bool has_constructor;
            iron_result_t constructor_result;

            constructor_result = generic_argument_has_default_constructor(argument, &has_constructor);
            if (!IRON_RESULT_OK(constructor_result)) {
                return constructor_result;
            }
            if (!has_constructor) {
                return IRON_ERROR(IRON_ERR_CONSTRAINT_VIOLATION, "A generic argument does not satisfy the public parameterless-constructor constraint");
            }
        }

        iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_GENERIC_PARAM_CONSTRAINT, IRON_TOKEN_INDEX(parameter->token), &constraint_row_index, &constraint_row_count);
        for (; constraint_row_index < constraint_row_count; constraint_row_index++) {
            iron_generic_param_constraint_row_t row;
            iron_runtime_type_t *constraint;
            iron_token_t constraint_token;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM_CONSTRAINT, constraint_row_index), &row)) ||
                row.owner != IRON_TOKEN_INDEX(parameter->token)) {
                continue;
            }

            constraint_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, row.constraint);
            if (IRON_TOKEN_TABLE(constraint_token) == IRON_TABLE_TYPE_SPEC) {
                constraint = iron_type_spec_resolve_in_context(assembly, constraint_token, type_context, type_context_count, method_context, method_context_count);
            } else {
                constraint = iron_type_resolve_token(assembly->module, constraint_token);
            }
            if (!constraint) {
                return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Cannot resolve a generic parameter constraint");
            }
            if (argument != constraint && !iron_type_is_assignable_to(argument, constraint)) {
                iron_bool satisfies_constraint;

                satisfies_constraint = IRON_FALSE;
                if (argument->kind == IRON_KIND_GENERIC_PARAM) {
                    iron_result_t implication_result;

                    implication_result = generic_parameter_satisfies_explicit_constraint(argument, constraint, 0, &satisfies_constraint);
                    if (!IRON_RESULT_OK(implication_result)) {
                        return implication_result;
                    }
                }
                if (!satisfies_constraint) {
                    return IRON_ERROR(IRON_ERR_CONSTRAINT_VIOLATION, "A generic argument does not satisfy an explicit type constraint");
                }
            }
        }
    }

    return IRON_SUCCESS;
}

iron_result_t iron_type_validate_generic_arguments(iron_runtime_type_t *definition, iron_runtime_type_t **args, iron_u32 arg_count)
{
    if (!definition || !definition->module || !definition->module->assembly || !definition->is_generic_definition) {
        return IRON_ERROR(IRON_ERR_INVALID_GENERIC_ARGS, "Type is not a generic type definition");
    }

    return validate_generic_argument_set(definition->module->assembly,
                                         definition->generic_params,
                                         definition->generic_param_count,
                                         args,
                                         arg_count,
                                         args,
                                         arg_count,
                                         NULL,
                                         0);
}

iron_result_t iron_method_validate_generic_arguments(iron_runtime_method_t *definition, iron_runtime_type_t **args, iron_u32 arg_count)
{
    iron_runtime_type_t **type_context;
    iron_u32 type_context_count;

    if (!definition || !definition->declaring_type || !definition->declaring_type->module || !definition->declaring_type->module->assembly || !definition->is_generic_definition) {
        return IRON_ERROR(IRON_ERR_INVALID_GENERIC_ARGS, "Method is not a generic method definition");
    }

    type_context = definition->declaring_type->is_generic_instance ? definition->declaring_type->generic_args : definition->declaring_type->generic_params;
    type_context_count = definition->declaring_type->is_generic_instance ? definition->declaring_type->generic_arg_count : definition->declaring_type->generic_param_count;
    return validate_generic_argument_set(definition->declaring_type->module->assembly,
                                         definition->generic_params,
                                         definition->generic_param_count,
                                         args,
                                         arg_count,
                                         type_context,
                                         type_context_count,
                                         args,
                                         arg_count);
}

iron_result_t iron_generic_parameter_get_constraints(iron_runtime_type_t *parameter,
                                                      iron_allocator_t *allocator,
                                                      iron_runtime_type_t ***constraints,
                                                      iron_u32 *constraint_count)
{
    iron_assembly_t *assembly;
    iron_runtime_type_t **type_context;
    iron_runtime_type_t **method_context;
    iron_u32 type_context_count;
    iron_u32 method_context_count;
    iron_u32 metadata_count;
    iron_u32 metadata_index;
    iron_u32 result_index;

    if (!parameter || parameter->kind != IRON_KIND_GENERIC_PARAM || !parameter->module || !parameter->module->assembly || !constraints || !constraint_count) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Generic constraints require a generic parameter descriptor");
    }

    allocator = allocator ? allocator : parameter->module->assembly->allocator;
    assembly = parameter->module->assembly;
    type_context = NULL;
    type_context_count = 0;
    method_context = NULL;
    method_context_count = 0;
    if (parameter->declaring_method) {
        iron_runtime_type_t *declaring_type;

        declaring_type = parameter->declaring_method->declaring_type;
        if (declaring_type) {
            type_context = declaring_type->is_generic_instance ? declaring_type->generic_args : declaring_type->generic_params;
            type_context_count = declaring_type->is_generic_instance ? declaring_type->generic_arg_count : declaring_type->generic_param_count;
        }
        method_context = parameter->declaring_method->generic_params;
        method_context_count = parameter->declaring_method->generic_param_count;
    } else if (parameter->declaring_type) {
        type_context = parameter->declaring_type->generic_params;
        type_context_count = parameter->declaring_type->generic_param_count;
    }

    *constraints = NULL;
    *constraint_count = 0;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_GENERIC_PARAM_CONSTRAINT, IRON_TOKEN_INDEX(parameter->token), &metadata_index, &metadata_count);
    for (; metadata_index < metadata_count; metadata_index++) {
        iron_generic_param_constraint_row_t row;

        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM_CONSTRAINT, metadata_index), &row)) &&
            row.owner == IRON_TOKEN_INDEX(parameter->token)) {
            (*constraint_count)++;
        }
    }

    if (*constraint_count == 0) {
        return IRON_SUCCESS;
    }

    *constraints = (iron_runtime_type_t **)iron_alloc(allocator, (iron_size)*constraint_count * sizeof(iron_runtime_type_t *));
    if (!*constraints) {
        *constraint_count = 0;
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate generic parameter constraints");
    }

    result_index = 0;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_GENERIC_PARAM_CONSTRAINT, IRON_TOKEN_INDEX(parameter->token), &metadata_index, &metadata_count);
    for (; metadata_index < metadata_count; metadata_index++) {
        iron_generic_param_constraint_row_t row;
        iron_runtime_type_t *constraint;
        iron_token_t constraint_token;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM_CONSTRAINT, metadata_index), &row)) ||
            row.owner != IRON_TOKEN_INDEX(parameter->token)) {
            continue;
        }

        constraint_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, row.constraint);
        if (IRON_TOKEN_TABLE(constraint_token) == IRON_TABLE_TYPE_SPEC) {
            constraint = iron_type_spec_resolve_in_context(assembly, constraint_token, type_context, type_context_count, method_context, method_context_count);
        } else {
            constraint = iron_type_resolve_token(assembly->module, constraint_token);
        }
        if (!constraint) {
            iron_free(allocator, *constraints, (iron_size)*constraint_count * sizeof(iron_runtime_type_t *));
            *constraints = NULL;
            *constraint_count = 0;
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Cannot resolve a generic parameter constraint");
        }

        (*constraints)[result_index++] = constraint;
    }

    return IRON_SUCCESS;
}

iron_bool iron_type_contains_generic_parameters(const iron_runtime_type_t *type)
{
    iron_u32 argument_index;

    if (!type) {
        return IRON_FALSE;
    }
    if (type->kind == IRON_KIND_GENERIC_PARAM || type->is_generic_definition) {
        return IRON_TRUE;
    }
    if (type->element && iron_type_contains_generic_parameters(type->element)) {
        return IRON_TRUE;
    }

    for (argument_index = 0; argument_index < type->generic_arg_count; argument_index++) {
        if (iron_type_contains_generic_parameters(type->generic_args[argument_index])) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

static iron_bool instantiate_field_signature(iron_assembly_t *assembly,
                                             const iron_runtime_field_t *definition_field,
                                             iron_runtime_type_t **type_arguments,
                                             iron_u32 type_argument_count,
                                             iron_bool defer_class_instance,
                                             iron_runtime_field_t *field)
{
    iron_field_row_t field_row;
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_result_t result;

    result = iron_metadata_read_row(&assembly->metadata, definition_field->token, &field_row);
    if (!IRON_RESULT_OK(result)) {
        return IRON_FALSE;
    }

    result = iron_metadata_get_blob(&assembly->metadata, field_row.signature, &signature, &signature_size);
    if (!IRON_RESULT_OK(result) || signature_size < 2 || signature[0] != IRON_CALL_FIELD) {
        return IRON_FALSE;
    }

    /* A field of a generic class type (GENERICINST CLASS, II.23.2.12) is a reference whatever its arguments: its type is
     * instantiated on first use, as .NET does, so class C<T> { C<C<T>> Next; } does not expand without end. */
    if (defer_class_instance && signature_size > 2 && signature[1] == IRON_TYPE_GENERICINST && signature[2] == IRON_TYPE_CLASS) {
        field->field_type = NULL;
        field->field_type_deferred = IRON_TRUE;
        field->element_type = IRON_TYPE_CLASS;
        field->size = (iron_u32)sizeof(void *);
        return IRON_TRUE;
    }

    iron_sig_init(&reader, signature, signature_size);
    reader.pos = 1;
    field->field_type = iron_signature_resolve_type(assembly,
                                               &reader,
                                               type_arguments,
                                               type_argument_count,
                                               NULL,
                                               0,
                                               &field->element_type,
                                               &field->generic_param_index);
    if (!field->field_type) {
        return IRON_FALSE;
    }
    field->field_type_deferred = IRON_FALSE;

    if (iron_type_is_managed_reference(field->field_type)) {
        field->element_type = IRON_TYPE_CLASS;
    } else if (field->field_type->element_type != IRON_TYPE_END) {
        field->element_type = field->field_type->element_type;
    } else {
        field->element_type = IRON_TYPE_VALUETYPE;
    }

    /* A field's type may not be laid out yet: the instantiation itself (struct G<T> { static G<T> Default; }) or a type
     * still loading further up the call stack. The layout of the instantiation sizes the field later. */
    field->size = (iron_u32)iron_type_storage_size(field->field_type);
    return field->size != 0 || !field->field_type->layout_computed;
}

iron_runtime_type_t *iron_field_resolve_deferred_type(iron_runtime_field_t *field)
{
    iron_runtime_type_t *declaring_type;

    if (!field || !field->field_type_deferred) {
        return field ? field->field_type : NULL;
    }
    declaring_type = field->declaring_type;
    if (!declaring_type || !declaring_type->module || !declaring_type->module->assembly ||
        !instantiate_field_signature(declaring_type->module->assembly, field, declaring_type->generic_args, declaring_type->generic_arg_count, IRON_FALSE, field)) {
        return NULL;
    }
    /* The field was laid out as a reference from its signature; a CLASS signature naming a value type is invalid
     * metadata, and the field stays without a type so every access fails instead of reading past its storage. */
    if (!iron_type_is_managed_reference(field->field_type) || field->size != (iron_u32)sizeof(void *)) {
        field->field_type = NULL;
        field->size = (iron_u32)sizeof(void *);
        return NULL;
    }
    return field->field_type;
}

static iron_runtime_type_t *instantiate_base_type(iron_runtime_type_t *definition,
                                                  iron_runtime_type_t **type_arguments,
                                                  iron_u32 type_argument_count)
{
    iron_assembly_t *assembly;
    iron_type_def_row_t type_row;
    iron_token_t base_token;

    if (!definition->module || !definition->module->assembly || definition->token == 0) {
        return definition->base_type;
    }

    assembly = definition->module->assembly;
    if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, definition->token, &type_row)) || type_row.extends == 0) {
        return NULL;
    }

    base_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, type_row.extends);
    if (IRON_TOKEN_TABLE(base_token) == IRON_TABLE_TYPE_SPEC) {
        return iron_type_spec_resolve(assembly, base_token, type_arguments, type_argument_count);
    }

    return iron_type_resolve_token(definition->module, base_token);
}

static iron_bool instantiate_interfaces(iron_runtime_type_t *instance,
                                        iron_runtime_type_t *definition,
                                        iron_runtime_type_t **type_arguments,
                                        iron_u32 type_argument_count)
{
    iron_assembly_t *assembly;
    iron_u32 interface_rows;
    iron_u32 row_index;
    iron_u32 interface_index;

    if (!definition->module || !definition->module->assembly) {
        return definition->interface_count == 0;
    }

    assembly = definition->module->assembly;
    interface_rows = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_INTERFACE_IMPL);
    if (definition->interface_count == 0) {
        return IRON_TRUE;
    }

    instance->interfaces = (iron_runtime_type_t **)iron_alloc(assembly->allocator, definition->interface_count * sizeof(iron_runtime_type_t *));
    if (!instance->interfaces) {
        return IRON_FALSE;
    }
    memset(instance->interfaces, 0, definition->interface_count * sizeof(iron_runtime_type_t *));

    interface_index = 0;
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_INTERFACE_IMPL, IRON_TOKEN_INDEX(definition->token), &row_index, &interface_rows);
    for (; row_index < interface_rows; row_index++) {
        iron_interface_impl_row_t row;
        iron_runtime_type_t *interface_type;
        iron_token_t interface_token;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_INTERFACE_IMPL, row_index), &row)) ||
            IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row.class_) != definition->token) {
            continue;
        }

        interface_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_DEF_OR_REF, row.interface_);
        if (IRON_TOKEN_TABLE(interface_token) == IRON_TABLE_TYPE_SPEC) {
            interface_type = iron_type_spec_resolve(assembly, interface_token, type_arguments, type_argument_count);
        } else {
            interface_type = iron_type_resolve_token(definition->module, interface_token);
        }

        if (!interface_type || interface_index >= definition->interface_count) {
            return IRON_FALSE;
        }
        instance->interfaces[interface_index++] = interface_type;
    }

    instance->interface_count = interface_index;
    return interface_index == definition->interface_count;
}

iron_result_t iron_generic_parameters_load(iron_assembly_t *assembly,
                                             iron_token_t owner_token,
                                             iron_runtime_type_t ***out_parameters,
                                             iron_u32 *out_parameter_count)
{
    iron_u32 first_row;
    iron_u32 end_row;
    iron_u32 owner_key;
    iron_u32 row_index;
    iron_u32 generic_param_count;
    iron_runtime_type_t **parameters;
    iron_u32 parameter_index;

    if (!assembly || !out_parameters || !out_parameter_count) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid generic parameter metadata arguments");
    }

    *out_parameters = NULL;
    *out_parameter_count = 0;
    if (!iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_TYPE_OR_METHOD_DEF, owner_token, &owner_key)) {
        return IRON_SUCCESS;
    }
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_GENERIC_PARAM, owner_key, &first_row, &end_row);
    generic_param_count = 0;
    for (row_index = first_row; row_index < end_row; row_index++) {
        iron_generic_param_row_t row;
        iron_token_t owner;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM, row_index), &row))) {
            continue;
        }

        owner = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_OR_METHOD_DEF, row.owner);
        if (owner == owner_token) {
            generic_param_count++;
        }
    }

    if (generic_param_count == 0) {
        return IRON_SUCCESS;
    }

    parameters = (iron_runtime_type_t **)iron_alloc(assembly->allocator, (iron_size)generic_param_count * sizeof(iron_runtime_type_t *));
    if (!parameters) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate generic parameter descriptors");
    }
    memset(parameters, 0, (iron_size)generic_param_count * sizeof(iron_runtime_type_t *));

    for (row_index = first_row; row_index < end_row; row_index++) {
        iron_generic_param_row_t row;
        iron_runtime_type_t *parameter;
        iron_token_t owner;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM, row_index), &row))) {
            continue;
        }

        owner = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_TYPE_OR_METHOD_DEF, row.owner);
        if (owner != owner_token || row.number >= generic_param_count || parameters[row.number]) {
            continue;
        }

        parameter = (iron_runtime_type_t *)iron_alloc(assembly->allocator, sizeof(iron_runtime_type_t));
        if (!parameter) {
            iron_generic_parameters_free(assembly->allocator, parameters, generic_param_count);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a generic parameter descriptor");
        }

        memset(parameter, 0, sizeof(*parameter));
        parameter->token = IRON_MAKE_TOKEN(IRON_TABLE_GENERIC_PARAM, row_index);
        parameter->module = assembly->module;
        parameter->name = iron_metadata_get_string(&assembly->metadata, row.name);
        parameter->full_name = parameter->name;
        parameter->kind = IRON_KIND_GENERIC_PARAM;
        parameter->element_type = IRON_TOKEN_TABLE(owner_token) == IRON_TABLE_METHOD_DEF ? IRON_TYPE_MVAR : IRON_TYPE_VAR;
        parameter->attrs = row.flags;
        parameter->generic_parameter_position = row.number;
        parameter->instance_size = (iron_u32)sizeof(void *);
        parameter->alignment = (iron_u32)sizeof(void *);
        parameter->layout_computed = IRON_TRUE;
        parameters[row.number] = parameter;
    }

    for (parameter_index = 0; parameter_index < generic_param_count; parameter_index++) {
        if (!parameters[parameter_index]) {
            iron_generic_parameters_free(assembly->allocator, parameters, generic_param_count);
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Generic parameter numbering is incomplete or duplicated");
        }
    }

    for (parameter_index = 0; parameter_index < generic_param_count; parameter_index++) {
        if (!iron_domain_register_descriptor(assembly->domain, parameters[parameter_index])) {
            iron_generic_parameters_free(assembly->allocator, parameters, generic_param_count);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to index a generic parameter descriptor");
        }
    }

    *out_parameters = parameters;
    *out_parameter_count = generic_param_count;
    return IRON_SUCCESS;
}

static iron_runtime_method_t *find_instantiated_method(iron_runtime_type_t *instance, const iron_runtime_method_t *definition_method)
{
    iron_u32 method_index;

    if (!instance || !definition_method) {
        return NULL;
    }

    for (method_index = 0; method_index < instance->method_count; method_index++) {
        iron_runtime_method_t *method;

        method = instance->methods[method_index];
        if (method && method->token == definition_method->token) {
            return method;
        }
    }

    return NULL;
}

/* Whether type, or a type it is constructed from, has not reached IRON_LOAD_HIERARCHY: its base type and interfaces,
 * which constraint checks read, are not known yet. */
static iron_bool type_hierarchy_pending(const iron_runtime_type_t *type, iron_u32 depth)
{
    iron_u32 index;

    if (!type || depth >= IRON_SIGNATURE_MAX_DEPTH) {
        return IRON_FALSE;
    }
    if (type->element) {
        return type_hierarchy_pending(type->element, depth + 1);
    }
    if (type->kind == IRON_KIND_GENERIC_PARAM) {
        return IRON_FALSE;
    }
    if (type->load_level < IRON_LOAD_HIERARCHY) {
        return IRON_TRUE;
    }
    for (index = 0; index < type->generic_arg_count; index++) {
        if (type_hierarchy_pending(type->generic_args[index], depth + 1)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Checks the constraints of an instantiation once its arguments know their hierarchy (II.10.1.7): a type named while
 * its arguments still load (class Foo : Base<Foo> where T : Base<T>) is checked at its next use. A violation fails the
 * instantiation for good. */
static iron_bool check_instance_constraints(iron_runtime_type_t *instance)
{
    iron_u32 index;

    if (!instance->constraints_pending) {
        return IRON_TRUE;
    }
    for (index = 0; index < instance->generic_arg_count; index++) {
        if (type_hierarchy_pending(instance->generic_args[index], 0)) {
            return IRON_TRUE;
        }
    }
    instance->constraints_pending = IRON_FALSE;
    if (!IRON_RESULT_OK(iron_type_validate_generic_arguments(instance->generic_definition, instance->generic_args, instance->generic_arg_count))) {
        instance->load_level = IRON_LOAD_FAILED;
        return IRON_FALSE;
    }
    return IRON_TRUE;
}

static iron_bool complete_generic_instance(iron_domain_t *domain, iron_runtime_type_t *inst_type);

/* How deeply generic instances nest in type (List<List<int>> is 2). */
static iron_u32 generic_nesting(const iron_runtime_type_t *type, iron_u32 limit)
{
    iron_u32 deepest = 0;
    iron_u32 index;

    if (!type || limit == 0) {
        return 0;
    }
    if (type->element) {
        return generic_nesting(type->element, limit);
    }
    for (index = 0; index < type->generic_arg_count; index++) {
        iron_u32 nesting = generic_nesting(type->generic_args[index], limit - 1);

        deepest = nesting > deepest ? nesting : deepest;
    }
    return type->is_generic_instance ? deepest + 1 : 0;
}

/* The instance of definition over args, made once per structure (constructed_types.c). Its identity is published first,
 * so a signature or constraint that names it again while it loads (CRTP, class C<T> { C<C<T>> Next; }) finds it; its
 * members are cloned once the definition has loaded. */
iron_runtime_type_t *iron_type_make_generic(iron_domain_t *domain,
                                            iron_runtime_type_t *definition,
                                            iron_runtime_type_t **args,
                                            iron_u32 arg_count)
{
    iron_runtime_type_t *inst_type;
    iron_u32 i;

    if (!domain || !definition || !args || arg_count == 0 || !definition->is_generic_definition || arg_count != definition->generic_param_count ||
        definition->load_level == IRON_LOAD_FAILED) {
        return NULL;
    }
    for (i = 0; i < arg_count; i++) {
        if (!args[i] || args[i]->load_level == IRON_LOAD_FAILED) {
            return NULL;
        }
    }

    inst_type = iron_constructed_type_lookup(domain, definition, args, arg_count);
    if (inst_type) {
        if (inst_type->load_level == IRON_LOAD_IDENTITY && !inst_type->loading && definition->load_level == IRON_LOAD_COMPLETE) {
            (void)complete_generic_instance(domain, inst_type);
        }
        if (!check_instance_constraints(inst_type) || inst_type->load_level == IRON_LOAD_FAILED) {
            return NULL;
        }
        return inst_type;
    }

    /* II.9.2 requires the closure of a type's instantiations to be finite; a base or interface that names the type over
     * a larger argument (class Expand<T> : Base<Expand<Expand<T>>>) expands without end. .NET rejects it with
     * TypeLoadException; IronNet refuses instances nested deeper than any finite program needs. */
    for (i = 0; i < arg_count; i++) {
        if (generic_nesting(args[i], IRON_GENERIC_MAX_NESTING) + 1 >= IRON_GENERIC_MAX_NESTING) {
            return NULL;
        }
    }

    inst_type = (iron_runtime_type_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_type_t));
    if (!inst_type) {
        return NULL;
    }
    memset(inst_type, 0, sizeof(iron_runtime_type_t));
    inst_type->token = definition->token;
    inst_type->module = definition->module;
    inst_type->name = definition->name;
    inst_type->namespace_ = definition->namespace_;
    inst_type->attrs = definition->attrs;
    inst_type->kind = definition->kind;
    inst_type->element_type = definition->element_type;
    inst_type->packing_size = definition->packing_size;
    inst_type->metadata_size = definition->metadata_size;
    inst_type->generic_definition = definition;
    inst_type->is_generic_instance = IRON_TRUE;
    inst_type->declaring_type = definition->declaring_type;
    inst_type->generic_args = (iron_runtime_type_t **)iron_alloc(domain->allocator, arg_count * sizeof(iron_runtime_type_t *));
    if (!inst_type->generic_args) {
        iron_free(domain->allocator, inst_type, sizeof(iron_runtime_type_t));
        return NULL;
    }
    for (i = 0; i < arg_count; i++) {
        inst_type->generic_args[i] = args[i];
    }
    inst_type->generic_arg_count = arg_count;
    inst_type->load_level = IRON_LOAD_IDENTITY;
    inst_type->constraints_pending = IRON_TRUE;
    if (!iron_constructed_type_publish(domain, inst_type)) {
        iron_free(domain->allocator, inst_type->generic_args, arg_count * sizeof(iron_runtime_type_t *));
        iron_free(domain->allocator, inst_type, sizeof(iron_runtime_type_t));
        return NULL;
    }

    if (!check_instance_constraints(inst_type)) {
        return NULL;
    }
    if (definition->load_level == IRON_LOAD_COMPLETE && !complete_generic_instance(domain, inst_type)) {
        return NULL;
    }
    return inst_type->load_level == IRON_LOAD_FAILED ? NULL : inst_type;
}

iron_bool iron_generic_instance_complete(iron_runtime_type_t *instance)
{
    iron_domain_t *domain;

    if (!instance->is_generic_instance || instance->load_level != IRON_LOAD_IDENTITY || instance->loading) {
        return instance->load_level != IRON_LOAD_FAILED;
    }
    if (!instance->generic_definition || instance->generic_definition->load_level != IRON_LOAD_COMPLETE || !instance->module) {
        return IRON_FALSE;
    }
    domain = instance->module->assembly->domain;
    return complete_generic_instance(domain, instance);
}

/* Instantiates the hierarchy and members of a published instance; on failure the instance is marked failed and stays
 * owned by the table of constructed types. */
static iron_bool complete_generic_instance(iron_domain_t *domain, iron_runtime_type_t *inst_type)
{
    iron_runtime_type_t *definition = inst_type->generic_definition;
    iron_runtime_type_t **args = inst_type->generic_args;
    iron_u32 arg_count = inst_type->generic_arg_count;
    iron_u32 i;

    inst_type->loading = IRON_TRUE;
    inst_type->kind = definition->kind;
    inst_type->element_type = definition->element_type;
    inst_type->packing_size = definition->packing_size;
    inst_type->metadata_size = definition->metadata_size;
    inst_type->base_type = instantiate_base_type(definition, args, arg_count);
    if (definition->base_type && !inst_type->base_type) {
        goto instantiation_failed;
    }

    if (definition->field_count != 0) {
        inst_type->fields = (iron_runtime_field_t **)iron_alloc(domain->allocator, definition->field_count * sizeof(iron_runtime_field_t *));
        if (!inst_type->fields) {
            goto instantiation_failed;
        }

        memset(inst_type->fields, 0, definition->field_count * sizeof(iron_runtime_field_t *));
        inst_type->field_count = definition->field_count;
        for (i = 0; i < definition->field_count; i++) {
            iron_runtime_field_t *field;

            field = (iron_runtime_field_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_field_t));
            if (!field) {
                goto instantiation_failed;
            }

            memcpy(field, definition->fields[i], sizeof(iron_runtime_field_t));
            field->declaring_type = inst_type;
            if (!instantiate_field_signature(definition->module->assembly, definition->fields[i], args, arg_count, IRON_TRUE, field)) {
                iron_free(domain->allocator, field, sizeof(iron_runtime_field_t));
                goto instantiation_failed;
            }

            inst_type->fields[i] = field;
        }
    }

    if (!instantiate_interfaces(inst_type, definition, args, arg_count)) {
        goto instantiation_failed;
    }

    if (definition->method_count != 0) {
        inst_type->methods = (iron_runtime_method_t **)iron_alloc(domain->allocator, definition->method_count * sizeof(iron_runtime_method_t *));
        if (!inst_type->methods) {
            goto instantiation_failed;
        }

        memset(inst_type->methods, 0, definition->method_count * sizeof(iron_runtime_method_t *));
        inst_type->method_count = definition->method_count;
        for (i = 0; i < definition->method_count; i++) {
            iron_runtime_method_t *method;

            /* A definition whose method rows did not load (malformed metadata) cannot be instantiated. */
            if (!definition->methods[i]) {
                goto instantiation_failed;
            }
            method = (iron_runtime_method_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_method_t));
            if (!method) {
                goto instantiation_failed;
            }

            memcpy(method, definition->methods[i], sizeof(iron_runtime_method_t));
            method->token_cache = NULL;
            method->ir = NULL;
            method->declaring_type = inst_type;
            method->return_type = NULL;
            method->params = NULL;
            method->signature_loading = IRON_FALSE;
            method->signature_loaded = IRON_FALSE;
            method->locals = NULL;
            method->local_count = 0;
            method->generic_params = NULL;
            method->generic_param_count = 0;
            if (!IRON_RESULT_OK(iron_generic_parameters_load(definition->module->assembly, method->token, &method->generic_params, &method->generic_param_count))) {
                if (method->generic_params) {
                    iron_generic_parameters_free(domain->allocator, method->generic_params, method->generic_param_count);
                }
                iron_free(domain->allocator, method, sizeof(iron_runtime_method_t));
                goto instantiation_failed;
            }
            {
                iron_u32 parameter_index;

                for (parameter_index = 0; parameter_index < method->generic_param_count; parameter_index++) {
                    method->generic_params[parameter_index]->declaring_method = method;
                }
            }
            method->is_generic_definition = method->generic_param_count != 0;
            inst_type->methods[i] = method;
            if (method->kind == IRON_METHOD_STATIC_CONSTRUCTOR || (method->name && strcmp(method->name, ".cctor") == 0)) {
                inst_type->type_initializer = method;
            }
        }
    }

    if (definition->property_count != 0) {
        inst_type->properties = (iron_runtime_property_t **)iron_alloc(domain->allocator, (iron_size)definition->property_count * sizeof(iron_runtime_property_t *));
        if (!inst_type->properties) {
            goto instantiation_failed;
        }

        memset(inst_type->properties, 0, (iron_size)definition->property_count * sizeof(iron_runtime_property_t *));
        inst_type->property_count = definition->property_count;
        for (i = 0; i < definition->property_count; i++) {
            iron_runtime_property_t *property;

            property = (iron_runtime_property_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_property_t));
            if (!property) {
                goto instantiation_failed;
            }

            memcpy(property, definition->properties[i], sizeof(*property));
            property->declaring_type = inst_type;
            property->property_type = NULL;
            property->signature_loading = IRON_FALSE;
            property->signature_loaded = IRON_FALSE;
            property->index_params = NULL;
            property->index_param_count = 0;
            property->getter = find_instantiated_method(inst_type, definition->properties[i]->getter);
            property->setter = find_instantiated_method(inst_type, definition->properties[i]->setter);
            inst_type->properties[i] = property;
        }
    }

    if (definition->event_count != 0) {
        inst_type->events = (iron_runtime_event_t **)iron_alloc(domain->allocator, (iron_size)definition->event_count * sizeof(iron_runtime_event_t *));
        if (!inst_type->events) {
            goto instantiation_failed;
        }

        memset(inst_type->events, 0, (iron_size)definition->event_count * sizeof(iron_runtime_event_t *));
        inst_type->event_count = definition->event_count;
        for (i = 0; i < definition->event_count; i++) {
            iron_runtime_event_t *event;

            event = (iron_runtime_event_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_event_t));
            if (!event) {
                goto instantiation_failed;
            }

            memcpy(event, definition->events[i], sizeof(*event));
            event->declaring_type = inst_type;
            event->event_type = iron_event_resolve_type(definition->module->assembly, inst_type, event->event_type_token);
            event->add_method = find_instantiated_method(inst_type, definition->events[i]->add_method);
            event->remove_method = find_instantiated_method(inst_type, definition->events[i]->remove_method);
            event->raise_method = find_instantiated_method(inst_type, definition->events[i]->raise_method);
            if (!event->event_type) {
                iron_free(domain->allocator, event, sizeof(*event));
                goto instantiation_failed;
            }
            inst_type->events[i] = event;
        }
    }

    if (definition->nested_type_count != 0) {
        inst_type->nested_types = (iron_runtime_type_t **)iron_alloc(domain->allocator, (iron_size)definition->nested_type_count * sizeof(iron_runtime_type_t *));
        if (!inst_type->nested_types) {
            goto instantiation_failed;
        }
        memcpy(inst_type->nested_types, definition->nested_types, (iron_size)definition->nested_type_count * sizeof(iron_runtime_type_t *));
        inst_type->nested_type_count = definition->nested_type_count;
    }

    if (!IRON_RESULT_OK(iron_type_compute_layout(inst_type))) {
        goto instantiation_failed;
    }

    inst_type->load_level = IRON_LOAD_COMPLETE;
    inst_type->loading = IRON_FALSE;
    return IRON_TRUE;

instantiation_failed:
    inst_type->load_level = IRON_LOAD_FAILED;
    inst_type->loading = IRON_FALSE;
    return IRON_FALSE;
}

iron_runtime_method_t *iron_method_make_generic(iron_domain_t *domain,
                                                iron_runtime_method_t *definition,
                                                iron_runtime_type_t **args,
                                                iron_u32 arg_count)
{
    struct iron_generic_method_inst cache_key;
    iron_runtime_method_t *inst_method;
    iron_u32 i;

    if (!domain || !definition || !args || arg_count == 0 || !IRON_RESULT_OK(iron_method_validate_generic_arguments(definition, args, arg_count))) {
        return NULL;
    }

    cache_key.definition = definition;
    cache_key.args = args;
    cache_key.arg_count = arg_count;
    if (iron_hashmap_get(&domain->generic_method_cache, &cache_key, &inst_method)) {
        return inst_method;
    }

    inst_method = (iron_runtime_method_t *)iron_alloc(domain->allocator, sizeof(iron_runtime_method_t));
    if (!inst_method) {
        return NULL;
    }

    memcpy(inst_method, definition, sizeof(iron_runtime_method_t));
    inst_method->token_cache = NULL;
    inst_method->ir = NULL;
    inst_method->generic_definition = definition;
    inst_method->is_generic_instance = IRON_TRUE;
    inst_method->is_generic_definition = IRON_FALSE;
    inst_method->return_type = NULL;
    inst_method->params = NULL;
    inst_method->signature_loading = IRON_FALSE;
    inst_method->signature_loaded = IRON_FALSE;
    inst_method->locals = NULL;
    inst_method->local_count = 0;
    inst_method->generic_params = NULL;
    inst_method->generic_param_count = 0;

    inst_method->generic_args = (iron_runtime_type_t **)iron_alloc(domain->allocator, (iron_size)arg_count * sizeof(iron_runtime_type_t *));
    if (!inst_method->generic_args) {
        iron_free(domain->allocator, inst_method, sizeof(iron_runtime_method_t));
        return NULL;
    }

    for (i = 0; i < arg_count; i++) {
        inst_method->generic_args[i] = args[i];
    }
    inst_method->generic_arg_count = arg_count;

    cache_key.args = inst_method->generic_args;
    if (!iron_hashmap_set(&domain->generic_method_cache, &cache_key, &inst_method)) {
        iron_free(domain->allocator, inst_method->generic_args, (iron_size)arg_count * sizeof(iron_runtime_type_t *));
        iron_free(domain->allocator, inst_method, sizeof(iron_runtime_method_t));
        return NULL;
    }

    return inst_method;
}
