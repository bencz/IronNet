/*
 * IronNet CLR Interpreter
 * fields.c - Field descriptors: resolution, signatures, constants and RVA data
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

static void load_field_signature(iron_assembly_t *assembly, iron_runtime_field_t *field, iron_u32 signature_index)
{
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_result_t result;

    field->element_type = IRON_TYPE_OBJECT;
    field->size = (iron_u32)sizeof(void *);
    field->generic_param_index = (iron_u32)-1;

    result = iron_metadata_get_blob(&assembly->metadata, signature_index, &signature, &signature_size);
    if (!IRON_RESULT_OK(result) || signature_size < 2 || signature[0] != IRON_CALL_FIELD) {
        return;
    }

    iron_sig_init(&reader, signature, signature_size);
    reader.pos = 1;
    field->field_type = iron_signature_resolve_type(assembly, &reader, NULL, 0, NULL, 0, &field->element_type, &field->generic_param_index);

    if (field->field_type) {
        field->size = (iron_u32)iron_type_storage_size(field->field_type);
    } else {
        iron_size element_size;

        element_size = iron_element_type_size(field->element_type);
        if (element_size > 0) {
            field->size = (iron_u32)element_size;
        }
    }
}

static void load_field_rva_data(iron_assembly_t *assembly, iron_runtime_field_t *field, iron_u32 field_row_index)
{
    iron_u32 field_rva_count;
    iron_u32 field_rva_index;

    if (!assembly || !field || field_row_index == 0 || (field->attrs & IRON_FIELD_HAS_FIELD_RVA) == 0) {
        return;
    }

    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_FIELD_RVA, field_row_index, &field_rva_index, &field_rva_count);
    for (; field_rva_index < field_rva_count; field_rva_index++) {
        iron_field_rva_row_t row;
        const iron_u8 *data;
        iron_size available_size;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_FIELD_RVA, field_rva_index), &row)) || row.field != field_row_index) {
            continue;
        }

        if (!iron_pe_rva_to_span(&assembly->image, row.rva, &data, &available_size)) {
            return;
        }
        if (available_size > UINT32_MAX) {
            available_size = UINT32_MAX;
        }

        field->rva_data = data;
        field->rva_size = (iron_u32)available_size;
        return;
    }
}

static void load_field_constant(iron_assembly_t *assembly, iron_runtime_field_t *field, iron_u32 field_row_index)
{
    iron_u32 constant_count;
    iron_u32 constant_index;
    iron_u32 constant_key;

    if (!assembly || !field || field_row_index == 0 || (field->attrs & IRON_FIELD_HAS_DEFAULT) == 0) {
        return;
    }

    if (!iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_CONSTANT, IRON_MAKE_TOKEN(IRON_TABLE_FIELD, field_row_index), &constant_key)) {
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
        if (parent_token != IRON_MAKE_TOKEN(IRON_TABLE_FIELD, field_row_index)) {
            continue;
        }
        if (!IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, row.value, &data, &data_size))) {
            return;
        }

        field->has_constant = IRON_TRUE;
        field->constant_type = (iron_element_type_t)row.type;
        field->constant_data = data;
        field->constant_data_size = data_size;

        switch (field->constant_type) {
            case IRON_TYPE_BOOLEAN:
            case IRON_TYPE_I1:
            case IRON_TYPE_U1:
                if (data_size >= 1) {
                    field->constant_value.i32 = field->constant_type == IRON_TYPE_I1 ? (iron_i32)(iron_i8)data[0] : (iron_i32)data[0];
                }
                break;

            case IRON_TYPE_CHAR:
            case IRON_TYPE_I2:
            case IRON_TYPE_U2:
                if (data_size >= 2) {
                    iron_u16 value;

                    value = iron_read_u16_le(data);
                    field->constant_value.i32 = field->constant_type == IRON_TYPE_I2 ? (iron_i32)(iron_i16)value : (iron_i32)value;
                }
                break;

            case IRON_TYPE_I4:
            case IRON_TYPE_U4:
                if (data_size >= 4) {
                    field->constant_value.i32 = iron_read_i32_le(data);
                }
                break;

            case IRON_TYPE_I8:
            case IRON_TYPE_U8:
                if (data_size >= 8) {
                    field->constant_value.i64 = iron_read_i64_le(data);
                }
                break;

            case IRON_TYPE_R4:
                if (data_size >= 4) {
                    field->constant_value.f32 = iron_read_f32_le(data);
                }
                break;

            case IRON_TYPE_R8:
                if (data_size >= 8) {
                    field->constant_value.f64 = iron_read_f64_le(data);
                }
                break;

            default:
                break;
        }

        return;
    }
}

iron_runtime_field_t *iron_type_find_instance_field(iron_runtime_type_t *type, const char *name)
{
    iron_runtime_type_t *current;

    if (!type || !name) {
        return NULL;
    }

    for (current = type; current; current = current->base_type) {
        iron_u32 field_index;

        for (field_index = 0; field_index < current->field_count; field_index++) {
            iron_runtime_field_t *field;

            field = current->fields[field_index];
            if (field && (field->attrs & IRON_FIELD_STATIC) == 0 && field->name && strcmp(field->name, name) == 0) {
                return field;
            }
        }
    }

    return NULL;
}

/* The field a MemberRef of assembly names: declared by type or one of its bases (II.22.25), with its name and signature. */
static iron_runtime_field_t *find_member_reference_field(iron_assembly_t *assembly, const iron_member_ref_row_t *member_ref, iron_runtime_type_t *type,
                                                         const char *name)
{
    iron_runtime_type_t *current;

    for (current = type; current; current = current->base_type) {
        iron_u32 field_index;

        for (field_index = 0; field_index < current->field_count; field_index++) {
            iron_runtime_field_t *candidate = current->fields[field_index];

            if (candidate && candidate->name && strcmp(candidate->name, name) == 0 && iron_signature_matches_field_ref(assembly, member_ref, candidate)) {
                return candidate;
            }
        }
    }
    return NULL;
}

iron_runtime_field_t *iron_field_resolve_token(iron_module_t *module,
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
    
    if (table_id == IRON_TABLE_FIELD) {
        iron_field_row_t field_row;
        iron_result_t res;
        iron_runtime_field_t *field;

        if (!assembly->fields) {
            assembly->field_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_FIELD);
            assembly->fields = (iron_runtime_field_t *)iron_alloc(assembly->allocator, assembly->field_count * sizeof(iron_runtime_field_t));
            if (!assembly->fields) {
                assembly->field_count = 0;
                return NULL;
            }

            memset(assembly->fields, 0, assembly->field_count * sizeof(iron_runtime_field_t));
        }

        if (row_index > assembly->field_count) {
            return NULL;
        }

        field = &assembly->fields[row_index - 1];
        if (field->name) {
            return field;
        }

        res = iron_metadata_read_row(&assembly->metadata, token, &field_row);
        if (!IRON_RESULT_OK(res)) {
            return NULL;
        }

        field->token = token;
        field->name = iron_metadata_get_string(&assembly->metadata, field_row.name);
        field->attrs = field_row.flags;
        load_field_signature(assembly, field, field_row.signature);
        load_field_constant(assembly, field, row_index);
        load_field_rva_data(assembly, field, row_index);
        /* ThreadStaticAttribute applies to static fields only; .NET ignores it on instance and literal fields. */
        field->thread_static = iron_field_has_static_storage(field) &&
                               iron_has_well_known_attribute(module, token, IRON_WELL_KNOWN_THREAD_STATIC_ATTRIBUTE);

        {
            iron_u32 owner_row = iron_metadata_list_owner(&assembly->metadata, IRON_METADATA_LIST_TYPE_FIELDS, row_index);

            if (owner_row != 0) {
                field->declaring_type = iron_type_resolve_token(module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, owner_row));
            }
        }

        return field;
    } else if (table_id == IRON_TABLE_MEMBER_REF) {
        iron_member_ref_row_t member_ref;
        iron_result_t res;
        const char *field_name;
        iron_u32 class_token;
        iron_u32 class_table;

        res = iron_metadata_read_row(&assembly->metadata, token, &member_ref);
        if (!IRON_RESULT_OK(res)) return NULL;

        field_name = iron_metadata_get_string(&assembly->metadata, member_ref.name);
        if (!field_name) {
            return NULL;
        }
        class_token = iron_metadata_decode_coded(&assembly->metadata,
                                                  IRON_CODED_MEMBER_REF_PARENT,
                                                  member_ref.class_);
        class_table = IRON_TOKEN_TABLE(class_token);

        if (class_table == IRON_TABLE_TYPE_REF || class_table == IRON_TABLE_TYPE_DEF) {
            return find_member_reference_field(assembly, &member_ref, iron_type_resolve_token(module, class_token), field_name);
        }
        if (class_table == IRON_TABLE_TYPE_SPEC) {
            return find_member_reference_field(assembly, &member_ref, iron_type_spec_resolve_definition(assembly, class_token), field_name);
        }
    }
    
    return NULL;
}

iron_runtime_field_t *iron_field_resolve_token_in_context(iron_module_t *module,
                                                         iron_token_t token,
                                                         iron_runtime_type_t **type_arguments,
                                                         iron_u32 type_argument_count,
                                                         iron_runtime_type_t **method_arguments,
                                                         iron_u32 method_argument_count)
{
    iron_assembly_t *assembly;
    iron_member_ref_row_t member_ref;
    iron_token_t parent_token;
    const char *field_name;

    if (!module || !module->assembly) {
        return NULL;
    }
    assembly = module->assembly;
    if (IRON_TOKEN_TABLE(token) != IRON_TABLE_MEMBER_REF || !IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, token, &member_ref))) {
        return iron_field_resolve_token(module, token);
    }
    parent_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_MEMBER_REF_PARENT, member_ref.class_);
    if (IRON_TOKEN_TABLE(parent_token) != IRON_TABLE_TYPE_SPEC) {
        return iron_field_resolve_token(module, token);
    }
    field_name = iron_metadata_get_string(&assembly->metadata, member_ref.name);
    if (!field_name) {
        return NULL;
    }
    return find_member_reference_field(assembly, &member_ref,
                                       iron_type_spec_resolve_in_context(assembly, parent_token, type_arguments, type_argument_count, method_arguments,
                                                                         method_argument_count),
                                       field_name);
}
