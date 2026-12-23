/*
 * IronNet CLR Interpreter
 * methods.c - Method descriptors: MethodDef and MemberRef resolution, signatures, parameters, locals, bodies
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

void iron_params_free(iron_allocator_t *allocator, iron_runtime_param_t **parameters, iron_u32 parameter_count)
{
    iron_u32 parameter_index;

    if (!allocator || !parameters) {
        return;
    }

    for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
        if (parameters[parameter_index]) {
            iron_free(allocator, parameters[parameter_index], sizeof(iron_runtime_param_t));
        }
    }
    iron_free(allocator, parameters, (iron_size)parameter_count * sizeof(iron_runtime_param_t *));
}

void iron_method_release(iron_domain_t *domain, iron_runtime_method_t *method, iron_bool owns_body)
{
    iron_allocator_t *allocator = domain->allocator;

    iron_token_cache_release(&method->token_cache);
    if (method->ir && domain->method_ir_release) {
        domain->method_ir_release(method);
    }
    method->ir = NULL;
    if (owns_body && method->body) {
        iron_free_method_body(method->body, allocator);
        iron_free(allocator, method->body, sizeof(iron_method_body_t));
    }
    if (method->params) {
        iron_params_free(allocator, method->params, method->param_count);
    }
    if (method->locals) {
        iron_free(allocator, method->locals, (iron_size)method->local_count * sizeof(iron_runtime_type_t *));
    }
    if (method->generic_params) {
        iron_generic_parameters_free(allocator, method->generic_params, method->generic_param_count);
    }
    if (method->is_generic_instance && method->generic_args) {
        iron_free(allocator, method->generic_args, (iron_size)method->generic_arg_count * sizeof(iron_runtime_type_t *));
    }
}

static iron_runtime_method_t *find_member_reference_method(iron_assembly_t *assembly,
                                                          const iron_member_ref_row_t *member_ref,
                                                          iron_runtime_type_t *type,
                                                          const char *name)
{
    iron_runtime_type_t *current;

    if (!name) {
        return NULL;
    }

    for (current = type; current; current = current->base_type) {
        iron_u32 method_index;

        for (method_index = 0; method_index < current->method_count; method_index++) {
            iron_runtime_method_t *candidate;

            candidate = current->methods[method_index];
            if (candidate && candidate->name && strcmp(candidate->name, name) == 0 && iron_signature_matches_member_ref(assembly, member_ref, candidate)) {
                return candidate;
            }
        }
    }

    return NULL;
}

iron_runtime_method_t *iron_resolve_method_token(iron_assembly_t *assembly, iron_token_t token)
{
    iron_u32 table_id;
    iron_u32 row_index;
    iron_u32 method_count;
    iron_runtime_method_t *method;
    iron_method_def_row_t row;
    iron_result_t result;

    if (!assembly) return NULL;

    /* Extract table ID and row index from token */
    table_id = IRON_TOKEN_TABLE(token);
    row_index = IRON_TOKEN_INDEX(token);

    if (row_index == 0) return NULL;
    row_index--; /* Convert to 0-based index */

    /* Table 0x06 = MethodDef */
    if (table_id == IRON_TABLE_MEMBER_REF) {
        /* Handle MemberRef (0x0A) for cross-assembly references */
        iron_member_ref_row_t member_ref;
        iron_result_t res;
        const char *method_name;
        iron_u32 class_token;
        iron_u32 class_table;

        res = iron_metadata_read_row(&assembly->metadata, token, &member_ref);
        if (!IRON_RESULT_OK(res)) {
            return NULL;
        }

        method_name = iron_metadata_get_string(&assembly->metadata, member_ref.name);

        /* Decode the class (MemberRefParent coded index) */
        class_token = iron_metadata_decode_coded(&assembly->metadata,
                                                  IRON_CODED_MEMBER_REF_PARENT,
                                                  member_ref.class_);
        class_table = IRON_TOKEN_TABLE(class_token);

        IRON_DEBUG_META("MemberRef: method=%s class_=0x%X class_token=0x%08X class_table=0x%02X",
                       method_name, member_ref.class_, class_token, class_table);

        if (class_table == IRON_TABLE_TYPE_REF) {
            iron_runtime_type_t *type;

            type = iron_type_resolve_token(assembly->module, class_token);
            return find_member_reference_method(assembly, &member_ref, type, method_name);
        }
        else if (class_table == IRON_TABLE_TYPE_DEF) {
            /* Reference to type in same assembly */
            iron_type_def_row_t type_def;
            res = iron_metadata_read_row(&assembly->metadata, class_token, &type_def);
            if (IRON_RESULT_OK(res)) {
                /* Find method in the type's method list */
                iron_u32 method_start = type_def.method_list;
                iron_u32 method_end;
                iron_u32 type_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF);
                iron_u32 type_row = IRON_TOKEN_INDEX(class_token);
                iron_u32 m;
                
                if (type_row < type_count) {
                    iron_type_def_row_t next_type;
                    iron_token_t next_token = IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, type_row + 1);
                    if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, next_token, &next_type))) {
                        method_end = next_type.method_list;
                    } else {
                        method_end = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_DEF) + 1;
                    }
                } else {
                    method_end = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_DEF) + 1;
                }
                
                for (m = method_start; m < method_end; m++) {
                    iron_token_t method_token = IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, m);
                    iron_runtime_method_t *meth = iron_resolve_method_token(assembly, method_token);
                    if (meth && meth->name && strcmp(meth->name, method_name) == 0 && iron_signature_matches_member_ref(assembly, &member_ref, meth)) {
                        return meth;
                    }
                }
            }
        }
        else if (class_table == IRON_TABLE_TYPE_SPEC) {
            iron_type_spec_row_t type_spec;
            const iron_u8 *signature;
            iron_u32 signature_size;
            iron_sig_reader_t reader;
            iron_sig_reader_t validation_reader;
            iron_element_type_t element_type;
            iron_element_type_t class_or_value;
            iron_token_t definition_token;
            iron_runtime_type_t *type;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, class_token, &type_spec)) ||
                !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, type_spec.signature, &signature, &signature_size))) {
                return NULL;
            }

            iron_sig_init(&reader, signature, signature_size);
            validation_reader = reader;
            if (!iron_signature_skip_type(&validation_reader) || validation_reader.pos != validation_reader.size ||
                !IRON_RESULT_OK(iron_signature_read_element_type(&reader, &element_type)) || element_type != IRON_TYPE_GENERICINST ||
                !IRON_RESULT_OK(iron_sig_read_element_type(&reader, &class_or_value)) ||
                (class_or_value != IRON_TYPE_CLASS && class_or_value != IRON_TYPE_VALUETYPE) ||
                !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(&reader, &definition_token))) {
                return NULL;
            }

            /* Preserve the declaring-type chain for nested TypeRefs, and use the
             * shared signature reader for all compressed token widths. */
            type = iron_type_resolve_token(assembly->module, definition_token);
            return find_member_reference_method(assembly, &member_ref, type, method_name);
        }

        return NULL;
    }
    
    if (table_id != IRON_TABLE_METHOD_DEF) {
        return NULL;
    }
    
    /* Get method count from metadata */
    method_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_DEF);
    if (method_count == 0 || row_index >= method_count) {
        return NULL;
    }
    
    /* Allocate methods array if needed */
    if (!assembly->methods) {
        assembly->methods = (iron_runtime_method_t *)iron_alloc(
            assembly->domain->allocator,
            method_count * sizeof(iron_runtime_method_t));
        if (!assembly->methods) return NULL;
        memset(assembly->methods, 0, method_count * sizeof(iron_runtime_method_t));
        assembly->method_count = method_count;
    }
    
    method = &assembly->methods[row_index];
    
    /* Load method metadata if not already loaded */
    if (!method->name) {
        iron_u32 method_row = row_index + 1; /* 1-based */

        /* Read the MethodDef row */
        result = iron_metadata_read_row(&assembly->metadata, token, &row);
        if (!IRON_RESULT_OK(result)) {
            return NULL;
        }
        
        method->name = iron_metadata_get_string(&assembly->metadata, row.name);
        method->token = token;
        method->attrs = row.flags;
        method->impl_attrs = row.impl_flags;
        
        /* The declaring type is the TypeDef whose method list holds this row. */
        {
            iron_u32 owner_row = iron_metadata_list_owner(&assembly->metadata, IRON_METADATA_LIST_TYPE_METHODS, method_row);

            if (owner_row != 0) {
                method->declaring_type = iron_type_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, owner_row));
            }
        }
        
        if (!method->declaring_type) {
            method->name = NULL;
            return NULL;
        }

        result = iron_generic_parameters_load(assembly, method->token, &method->generic_params, &method->generic_param_count);
        if (!IRON_RESULT_OK(result)) {
            method->name = NULL;
            return NULL;
        }
        {
            iron_u32 parameter_index;

            for (parameter_index = 0; parameter_index < method->generic_param_count; parameter_index++) {
                method->generic_params[parameter_index]->declaring_method = method;
            }
        }
        method->is_generic_definition = method->generic_param_count != 0;

        if (row.signature > 0) {
            const iron_u8 *signature;
            iron_u32 signature_size;
            iron_sig_reader_t reader;
            iron_u32 signature_generic_count;

            result = iron_metadata_get_blob(&assembly->metadata, row.signature, &signature, &signature_size);
            if (!IRON_RESULT_OK(result)) {
                method->name = NULL;
                return NULL;
            }

            iron_sig_init(&reader, signature, signature_size);
            result = iron_sig_read_method_header(&reader, &method->calling_convention, &signature_generic_count, &method->param_count);
            if (!IRON_RESULT_OK(result) || signature_generic_count != method->generic_param_count) {
                method->name = NULL;
                return NULL;
            }
        }
        
        /* Check if this is an internal call */
        if ((row.impl_flags & IRON_IMPL_INTERNAL_CALL) != 0) {
            method->is_internal_call = IRON_TRUE;
        }
        
        /* Load method body if it has IL code */
        if (row.rva != 0 && !method->is_internal_call) {
            /* Parse method body from RVA */
            method->body = (iron_method_body_t *)iron_alloc(
                assembly->domain->allocator, sizeof(iron_method_body_t));
            if (method->body) {
                iron_result_t body_res = iron_parse_method_body(
                    &assembly->image, row.rva, method->body, assembly->domain->allocator);
                if (!IRON_RESULT_OK(body_res)) {
                    iron_free(assembly->domain->allocator, method->body, sizeof(iron_method_body_t));
                    method->body = NULL;
                } else if (!method->is_generic_definition &&
                           (!method->declaring_type || !iron_type_contains_generic_parameters(method->declaring_type))) {
                    body_res = iron_method_load_locals(assembly, method);
                    if (!IRON_RESULT_OK(body_res)) {
                        iron_free_method_body(method->body, assembly->domain->allocator);
                        iron_free(assembly->domain->allocator, method->body, sizeof(iron_method_body_t));
                        method->body = NULL;
                    }
                }
            }
        }
    }
    
    return method;
}

static void load_parameter_default(iron_assembly_t *assembly, iron_runtime_param_t *parameter)
{
    iron_u32 constant_count;
    iron_u32 constant_index;
    iron_u32 constant_key;

    if (!assembly || !parameter || parameter->token == 0 || (parameter->attrs & IRON_PARAM_HAS_DEFAULT) == 0) {
        return;
    }

    if (!iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_CONSTANT, parameter->token, &constant_key)) {
        return;
    }
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_CONSTANT, constant_key, &constant_index, &constant_count);
    for (; constant_index < constant_count; constant_index++) {
        iron_constant_row_t row;
        iron_token_t parent_token;
        const iron_u8 *data;
        iron_u32 data_size;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_CONSTANT, constant_index), &row))) {
            continue;
        }

        parent_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_HAS_CONSTANT, row.parent);
        if (parent_token != parameter->token || !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, row.value, &data, &data_size))) {
            continue;
        }

        parameter->has_default = IRON_TRUE;
        parameter->default_type = (iron_element_type_t)row.type;
        parameter->default_data = data;
        parameter->default_data_size = data_size;

        switch (parameter->default_type) {
            case IRON_TYPE_BOOLEAN:
            case IRON_TYPE_U1:
                if (data_size >= 1) {
                    parameter->default_value.i32 = (iron_i32)data[0];
                }
                break;

            case IRON_TYPE_I1:
                if (data_size >= 1) {
                    parameter->default_value.i32 = (iron_i32)(iron_i8)data[0];
                }
                break;

            case IRON_TYPE_CHAR:
            case IRON_TYPE_U2:
                if (data_size >= 2) {
                    parameter->default_value.i32 = (iron_i32)iron_read_u16_le(data);
                }
                break;

            case IRON_TYPE_I2:
                if (data_size >= 2) {
                    parameter->default_value.i32 = (iron_i32)(iron_i16)iron_read_u16_le(data);
                }
                break;

            case IRON_TYPE_I4:
            case IRON_TYPE_U4:
                if (data_size >= 4) {
                    parameter->default_value.i32 = iron_read_i32_le(data);
                }
                break;

            case IRON_TYPE_I8:
            case IRON_TYPE_U8:
                if (data_size >= 8) {
                    parameter->default_value.i64 = iron_read_i64_le(data);
                }
                break;

            case IRON_TYPE_R4:
                if (data_size >= 4) {
                    parameter->default_value.f32 = iron_read_f32_le(data);
                }
                break;

            case IRON_TYPE_R8:
                if (data_size >= 8) {
                    parameter->default_value.f64 = iron_read_f64_le(data);
                }
                break;

            default:
                break;
        }
        return;
    }
}

static iron_result_t load_method_parameter_metadata(iron_assembly_t *assembly,
                                                    iron_runtime_method_t *method,
                                                    const iron_method_def_row_t *method_row)
{
    iron_u32 method_index;
    iron_u32 parameter_start;
    iron_u32 parameter_end;
    iron_u32 row_index;

    if (!assembly || !method || !method_row) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid method parameter metadata arguments");
    }

    parameter_start = method_row->param_list;
    method_index = IRON_TOKEN_INDEX(method->token);
    if (method_index < iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_DEF)) {
        iron_method_def_row_t next_method;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, method_index + 1), &next_method))) {
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Cannot read the next MethodDef parameter range");
        }
        parameter_end = next_method.param_list;
    } else {
        parameter_end = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_PARAM) + 1;
    }

    for (row_index = parameter_start; row_index < parameter_end; row_index++) {
        iron_param_row_t row;
        iron_runtime_param_t *parameter;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PARAM, row_index), &row))) {
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Cannot read a Param row");
        }
        if (row.sequence == 0) {
            continue;
        }
        if (row.sequence > method->param_count || method->params[row.sequence - 1]->token != 0) {
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Method parameter sequence is outside its signature or duplicated");
        }

        parameter = method->params[row.sequence - 1];
        parameter->token = IRON_MAKE_TOKEN(IRON_TABLE_PARAM, row_index);
        parameter->name = iron_metadata_get_string(&assembly->metadata, row.name);
        parameter->attrs = row.flags;
        parameter->sequence = row.sequence;
        load_parameter_default(assembly, parameter);
    }

    return IRON_SUCCESS;
}

static iron_result_t load_method_signature(iron_assembly_t *assembly, iron_runtime_method_t *method, const iron_method_def_row_t *row)
{
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_runtime_type_t **type_arguments;
    iron_u32 type_argument_count;
    iron_u32 signature_generic_count;
    iron_u32 signature_parameter_count;
    iron_u32 parameter_index;
    iron_result_t result;

    if (!assembly || !method || !row) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid method signature arguments");
    }

    result = iron_metadata_get_blob(&assembly->metadata, row->signature, &signature, &signature_size);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    iron_sig_init(&reader, signature, signature_size);
    result = iron_sig_read_method_header(&reader, &method->calling_convention, &signature_generic_count, &signature_parameter_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    if (signature_generic_count != (method->is_generic_instance ? method->generic_arg_count : method->generic_param_count)) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Method signature generic arity does not match GenericParam metadata");
    }

    method->param_count = signature_parameter_count;
    type_arguments = method->declaring_type && method->declaring_type->is_generic_instance ? method->declaring_type->generic_args :
                     method->declaring_type ? method->declaring_type->generic_params : NULL;
    type_argument_count = method->declaring_type ? method->declaring_type->generic_param_count : 0;
    if (method->declaring_type && method->declaring_type->is_generic_instance) {
        type_argument_count = method->declaring_type->generic_arg_count;
    }

    method->return_type = iron_signature_resolve_type(assembly,
                                                 &reader,
                                                 type_arguments,
                                                 type_argument_count,
                                                 method->is_generic_instance ? method->generic_args : method->generic_params,
                                                 method->is_generic_instance ? method->generic_arg_count : method->generic_param_count,
                                                 NULL,
                                                 NULL);
    if (!method->return_type) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a method return type");
    }

    if (method->param_count != 0) {
        method->params = (iron_runtime_param_t **)iron_alloc(assembly->allocator, (iron_size)method->param_count * sizeof(iron_runtime_param_t *));
        if (!method->params) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate method parameter descriptors");
        }
        memset(method->params, 0, (iron_size)method->param_count * sizeof(iron_runtime_param_t *));
    }

    for (parameter_index = 0; parameter_index < method->param_count; parameter_index++) {
        iron_runtime_param_t *parameter;

        if (reader.pos < reader.size && reader.data[reader.pos] == IRON_TYPE_SENTINEL) {
            reader.pos++;
        }

        parameter = (iron_runtime_param_t *)iron_alloc(assembly->allocator, sizeof(iron_runtime_param_t));
        if (!parameter) {
            iron_params_free(assembly->allocator, method->params, method->param_count);
            method->params = NULL;
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a method parameter descriptor");
        }

        memset(parameter, 0, sizeof(*parameter));
        parameter->method = method;
        parameter->sequence = (iron_u16)(parameter_index + 1);
        parameter->param_type = iron_signature_resolve_type(assembly,
                                                       &reader,
                                                       type_arguments,
                                                       type_argument_count,
                                                       method->is_generic_instance ? method->generic_args : method->generic_params,
                                                       method->is_generic_instance ? method->generic_arg_count : method->generic_param_count,
                                                       NULL,
                                                       NULL);
        if (!parameter->param_type) {
            iron_free(assembly->allocator, parameter, sizeof(*parameter));
            iron_params_free(assembly->allocator, method->params, method->param_count);
            method->params = NULL;
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a method parameter type");
        }
        method->params[parameter_index] = parameter;
    }

    if (reader.pos != reader.size) {
        iron_params_free(assembly->allocator, method->params, method->param_count);
        method->params = NULL;
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Method signature has trailing data");
    }

    result = load_method_parameter_metadata(assembly, method, row);
    if (!IRON_RESULT_OK(result)) {
        iron_params_free(assembly->allocator, method->params, method->param_count);
        method->params = NULL;
        return result;
    }

    return IRON_SUCCESS;
}

iron_result_t iron_method_load_locals(iron_assembly_t *assembly, iron_runtime_method_t *method)
{
    iron_standalone_sig_row_t signature_row;
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_runtime_type_t **locals;
    iron_runtime_type_t **type_arguments;
    iron_u32 type_argument_count;
    iron_u32 local_count;
    iron_u32 local_index;
    iron_size locals_bytes;
    iron_result_t result;

    if (!assembly || !method || !method->body || method->body->local_var_sig_token == 0) {
        return IRON_SUCCESS;
    }
    if (IRON_TOKEN_TABLE(method->body->local_var_sig_token) != IRON_TABLE_STANDALONE_SIG) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Method local signature token does not reference StandAloneSig");
    }

    result = iron_metadata_read_row(&assembly->metadata, method->body->local_var_sig_token, &signature_row);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    result = iron_metadata_get_blob(&assembly->metadata, signature_row.signature, &signature, &signature_size);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    if (signature_size == 0 || signature[0] != IRON_CALL_LOCAL_SIG) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invalid method local signature header");
    }

    iron_sig_init(&reader, signature, signature_size);
    reader.pos = 1;
    result = iron_sig_read_compressed_u32(&reader, &local_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    if (!iron_size_mul_add(local_count, sizeof(iron_runtime_type_t *), 0, &locals_bytes)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Method local signature is too large");
    }

    locals = NULL;
    if (local_count != 0) {
        locals = (iron_runtime_type_t **)iron_alloc(assembly->allocator, locals_bytes);
        if (!locals) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate method local types");
        }
        memset(locals, 0, locals_bytes);
    }

    type_arguments = method->declaring_type ? method->declaring_type->generic_args : NULL;
    type_argument_count = method->declaring_type ? method->declaring_type->generic_arg_count : 0;
    for (local_index = 0; local_index < local_count; local_index++) {
        iron_size signature_offset;

        signature_offset = reader.pos;
        locals[local_index] = iron_signature_resolve_type(assembly, &reader, type_arguments, type_argument_count, method->generic_args, method->generic_arg_count, NULL, NULL);
        if (!locals[local_index]) {
            IRON_ERROR_META("Cannot resolve local %u of %s::%s at signature offset %zu (element 0x%02X)",
                            local_index,
                            method->declaring_type && method->declaring_type->full_name ? method->declaring_type->full_name : "<unknown type>",
                            method->name ? method->name : "<unknown method>",
                            signature_offset,
                            signature_offset < signature_size ? signature[signature_offset] : 0);
            iron_free(assembly->allocator, locals, (iron_size)local_count * sizeof(iron_runtime_type_t *));
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a method local type");
        }
    }
    if (reader.pos != reader.size) {
        iron_free(assembly->allocator, locals, (iron_size)local_count * sizeof(iron_runtime_type_t *));
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Method local signature has trailing data");
    }

    if (method->locals) {
        iron_free(assembly->allocator, method->locals, (iron_size)method->local_count * sizeof(iron_runtime_type_t *));
    }
    method->locals = locals;
    method->local_count = local_count;
    return IRON_SUCCESS;
}

iron_runtime_method_t *iron_type_find_method(iron_runtime_type_t *type,
                                              const char *name)
{
    iron_u32 i;
    iron_runtime_type_t *current;
    
    if (!type || !name) return NULL;
    
    /* Search in type hierarchy (current type first, then base types) */
    for (current = type; current != NULL; current = current->base_type) {
        /* Search in methods array */
        if (current->methods) {
            for (i = 0; i < current->method_count; i++) {
                if (current->methods[i] && current->methods[i]->name &&
                    strcmp(current->methods[i]->name, name) == 0) {
                    return current->methods[i];
                }
            }
        }
    }
    
    return NULL;
}

iron_runtime_method_t *iron_method_resolve_token(iron_module_t *module,
                                                 iron_token_t token)
{
    iron_assembly_t *assembly;
    
    if (!module || !module->assembly) return NULL;
    
    assembly = module->assembly;
    
    /* Use the existing iron_resolve_method_token which handles both MethodDef and MemberRef */
    return iron_resolve_method_token(assembly, token);
}

iron_result_t iron_method_load_signature(iron_runtime_method_t *method)
{
    iron_assembly_t *assembly;
    iron_method_def_row_t row;
    iron_result_t result;

    if (!method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null method");
    }
    if (method->signature_loaded) {
        return IRON_SUCCESS;
    }
    if (method->signature_loading) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Recursive method signature resolution");
    }
    if (!method->declaring_type || !method->declaring_type->module || !method->declaring_type->module->assembly || IRON_TOKEN_TABLE(method->token) != IRON_TABLE_METHOD_DEF) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Method has no MethodDef signature context");
    }

    assembly = method->declaring_type->module->assembly;
    result = iron_metadata_read_row(&assembly->metadata, method->token, &row);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    method->signature_loading = IRON_TRUE;
    result = load_method_signature(assembly, method, &row);
    method->signature_loading = IRON_FALSE;
    if (!IRON_RESULT_OK(result)) {
        method->return_type = NULL;
        return result;
    }

    method->signature_loaded = IRON_TRUE;
    return IRON_SUCCESS;
}

iron_result_t iron_method_load_body(iron_runtime_method_t *method)
{
    iron_assembly_t *assembly;
    iron_method_def_row_t row;
    iron_result_t res;
    
    if (!method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null method");
    }
    
    /* Already loaded? */
    if (method->body) {
        return IRON_SUCCESS;
    }
    
    /* Internal calls don't have IL bodies */
    if (method->is_internal_call) {
        return IRON_SUCCESS;
    }
    
    /* Find assembly from declaring type */
    if (!method->declaring_type || !method->declaring_type->module ||
        !method->declaring_type->module->assembly) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Method has no assembly context");
    }
    
    assembly = method->declaring_type->module->assembly;
    
    /* Read method row to get RVA */
    res = iron_metadata_read_row(&assembly->metadata, method->token, &row);
    if (!IRON_RESULT_OK(res)) {
        return res;
    }
    
    if (row.rva == 0) {
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "Method has no IL body");
    }
    
    /* Parse method body */
    method->body = (iron_method_body_t *)iron_alloc(
        assembly->domain->allocator, sizeof(iron_method_body_t));
    if (!method->body) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate method body");
    }
    
    res = iron_parse_method_body(&assembly->image, row.rva, 
                                  method->body, assembly->domain->allocator);
    if (!IRON_RESULT_OK(res)) {
        iron_free(assembly->domain->allocator, method->body, sizeof(iron_method_body_t));
        method->body = NULL;
        return res;
    }
    
    if (method->is_generic_definition || (method->declaring_type && iron_type_contains_generic_parameters(method->declaring_type))) {
        return IRON_SUCCESS;
    }

    return iron_method_load_locals(assembly, method);
}
