/*
 * IronNet CLR Interpreter
 * signature.c - Signature decoding, matching and resolution to runtime types
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

iron_result_t iron_signature_read_element_type(iron_sig_reader_t *reader, iron_element_type_t *out_element_type)
{
    iron_element_type_t element_type;
    iron_result_t result;

    result = iron_sig_read_element_type(reader, &element_type);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    while (element_type == IRON_TYPE_CMOD_OPT || element_type == IRON_TYPE_CMOD_REQD || element_type == IRON_TYPE_PINNED || element_type == IRON_TYPE_SENTINEL) {
        if (element_type == IRON_TYPE_CMOD_OPT || element_type == IRON_TYPE_CMOD_REQD) {
            iron_token_t modifier_token;

            result = iron_sig_read_type_def_or_ref(reader, &modifier_token);
            if (!IRON_RESULT_OK(result)) {
                return result;
            }
        }

        result = iron_sig_read_element_type(reader, &element_type);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }

    *out_element_type = element_type;
    return IRON_SUCCESS;
}

static iron_bool signature_type_skip_at_depth(iron_sig_reader_t *reader, iron_u32 depth)
{
    iron_element_type_t element_type;
    iron_result_t result;

    if (depth >= IRON_SIGNATURE_MAX_DEPTH) {
        return IRON_FALSE;
    }

    result = iron_signature_read_element_type(reader, &element_type);
    if (!IRON_RESULT_OK(result)) {
        return IRON_FALSE;
    }

    switch (element_type) {
        case IRON_TYPE_CLASS:
        case IRON_TYPE_VALUETYPE: {
            iron_token_t type_token;
            return IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reader, &type_token));
        }
        case IRON_TYPE_VAR:
        case IRON_TYPE_MVAR: {
            iron_u32 generic_index;
            return IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &generic_index));
        }
        case IRON_TYPE_PTR:
        case IRON_TYPE_BYREF:
        case IRON_TYPE_SZARRAY:
            return signature_type_skip_at_depth(reader, depth + 1);
        case IRON_TYPE_GENERICINST: {
            iron_element_type_t class_or_value;
            iron_token_t definition_token;
            iron_u32 argument_count;
            iron_u32 argument_index;

            result = iron_sig_read_element_type(reader, &class_or_value);
            if (!IRON_RESULT_OK(result) || (class_or_value != IRON_TYPE_CLASS && class_or_value != IRON_TYPE_VALUETYPE)) {
                return IRON_FALSE;
            }
            result = iron_sig_read_type_def_or_ref(reader, &definition_token);
            if (!IRON_RESULT_OK(result)) {
                return IRON_FALSE;
            }
            result = iron_sig_read_compressed_u32(reader, &argument_count);
            if (!IRON_RESULT_OK(result)) {
                return IRON_FALSE;
            }
            for (argument_index = 0; argument_index < argument_count; argument_index++) {
                if (!signature_type_skip_at_depth(reader, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        case IRON_TYPE_ARRAY: {
            iron_u32 rank;
            iron_u32 count;
            iron_u32 index;

            if (!signature_type_skip_at_depth(reader, depth + 1) || !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &rank)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &count))) {
                return IRON_FALSE;
            }
            for (index = 0; index < count; index++) {
                iron_u32 size;
                if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &size))) {
                    return IRON_FALSE;
                }
            }
            if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &count))) {
                return IRON_FALSE;
            }
            for (index = 0; index < count; index++) {
                iron_i32 lower_bound;
                if (!IRON_RESULT_OK(iron_sig_read_compressed_i32(reader, &lower_bound))) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        case IRON_TYPE_FNPTR: {
            iron_call_conv_t calling_convention;
            iron_u32 generic_param_count;
            iron_u32 param_count;
            iron_u32 param_index;

            if (!IRON_RESULT_OK(iron_sig_read_method_header(reader, &calling_convention, &generic_param_count, &param_count)) || !signature_type_skip_at_depth(reader, depth + 1)) {
                return IRON_FALSE;
            }
            for (param_index = 0; param_index < param_count; param_index++) {
                if (!signature_type_skip_at_depth(reader, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        default:
            return IRON_TRUE;
    }
}

iron_bool iron_signature_skip_type(iron_sig_reader_t *reader)
{
    return signature_type_skip_at_depth(reader, 0);
}

static iron_bool metadata_type_name(const iron_metadata_t *metadata, iron_token_t token, const char **out_namespace, const char **out_name)
{
    return IRON_RESULT_OK(iron_metadata_get_type_name(metadata, token, out_namespace, out_name));
}

static iron_bool metadata_type_tokens_equal(const iron_metadata_t *left_metadata,
                                            iron_token_t left_token,
                                            const iron_metadata_t *right_metadata,
                                            iron_token_t right_token)
{
    const char *left_namespace;
    const char *left_name;
    const char *right_namespace;
    const char *right_name;

    if (!metadata_type_name(left_metadata, left_token, &left_namespace, &left_name) ||
        !metadata_type_name(right_metadata, right_token, &right_namespace, &right_name)) {
        return IRON_FALSE;
    }

    if (!left_name || !right_name || strcmp(left_name, right_name) != 0) {
        return IRON_FALSE;
    }

    left_namespace = left_namespace ? left_namespace : "";
    right_namespace = right_namespace ? right_namespace : "";
    return strcmp(left_namespace, right_namespace) == 0;
}

typedef struct iron_signature_type_context {
    const iron_metadata_t *metadata;
    const iron_u8 *signature;
    iron_u32 signature_size;
} iron_signature_type_context_t;

static iron_bool signature_get_type_argument(const iron_signature_type_context_t *context, iron_u32 argument_index, iron_sig_reader_t *out_reader)
{
    iron_sig_reader_t reader;
    iron_element_type_t element_type;
    iron_element_type_t class_or_value;
    iron_token_t definition_token;
    iron_u32 argument_count;
    iron_u32 index;
    iron_size argument_start;

    if (!context || !context->signature || !out_reader) {
        return IRON_FALSE;
    }

    iron_sig_init(&reader, context->signature, context->signature_size);
    if (!IRON_RESULT_OK(iron_signature_read_element_type(&reader, &element_type)) || element_type != IRON_TYPE_GENERICINST ||
        !IRON_RESULT_OK(iron_sig_read_element_type(&reader, &class_or_value)) ||
        (class_or_value != IRON_TYPE_CLASS && class_or_value != IRON_TYPE_VALUETYPE) ||
        !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(&reader, &definition_token)) ||
        !IRON_RESULT_OK(iron_sig_read_compressed_u32(&reader, &argument_count)) || argument_index >= argument_count) {
        return IRON_FALSE;
    }

    for (index = 0; index < argument_index; index++) {
        if (!iron_signature_skip_type(&reader)) {
            return IRON_FALSE;
        }
    }

    argument_start = reader.pos;
    if (!iron_signature_skip_type(&reader)) {
        return IRON_FALSE;
    }

    iron_sig_init(out_reader, context->signature + argument_start, reader.pos - argument_start);
    return IRON_TRUE;
}

static iron_bool signature_type_matches_at_depth(const iron_metadata_t *definition_metadata,
                                                 iron_sig_reader_t *definition_reader,
                                                 const iron_signature_type_context_t *definition_type_context,
                                                 const iron_metadata_t *reference_metadata,
                                                 iron_sig_reader_t *reference_reader, iron_u32 depth)
{
    iron_element_type_t definition_type;
    iron_element_type_t reference_type;
    iron_size reference_type_start;

    if (depth >= IRON_SIGNATURE_MAX_DEPTH) {
        return IRON_FALSE;
    }

    reference_type_start = reference_reader->pos;

    if (!IRON_RESULT_OK(iron_signature_read_element_type(definition_reader, &definition_type)) ||
        !IRON_RESULT_OK(iron_signature_read_element_type(reference_reader, &reference_type))) {
        return IRON_FALSE;
    }

    if (definition_type == IRON_TYPE_VAR) {
        iron_u32 definition_index;
        iron_u32 reference_index;
        iron_sig_reader_t type_argument_reader;

        if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_index))) {
            return IRON_FALSE;
        }

        if (reference_type == IRON_TYPE_VAR) {
            return IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_index)) && definition_index == reference_index;
        }

        if (signature_get_type_argument(definition_type_context, definition_index, &type_argument_reader)) {
            reference_reader->pos = reference_type_start;
            return signature_type_matches_at_depth(definition_type_context->metadata, &type_argument_reader, NULL, reference_metadata, reference_reader, depth + 1);
        }

        return IRON_FALSE;
    }

    if (definition_type == IRON_TYPE_MVAR) {
        iron_u32 definition_index;
        iron_u32 reference_index;

        return reference_type == IRON_TYPE_MVAR && IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_index)) &&
               IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_index)) && definition_index == reference_index;
    }

    if (definition_type != reference_type && !((definition_type == IRON_TYPE_CLASS || definition_type == IRON_TYPE_VALUETYPE) &&
                                                (reference_type == IRON_TYPE_CLASS || reference_type == IRON_TYPE_VALUETYPE))) {
        return IRON_FALSE;
    }

    switch (definition_type) {
        case IRON_TYPE_CLASS:
        case IRON_TYPE_VALUETYPE: {
            iron_token_t definition_token;
            iron_token_t reference_token;

            return IRON_RESULT_OK(iron_sig_read_type_def_or_ref(definition_reader, &definition_token)) &&
                   IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reference_reader, &reference_token)) &&
                   metadata_type_tokens_equal(definition_metadata, definition_token, reference_metadata, reference_token);
        }
        case IRON_TYPE_VAR:
        case IRON_TYPE_MVAR: {
            iron_u32 definition_index;
            iron_u32 reference_index;

            return IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_index)) &&
                   IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_index)) && definition_index == reference_index;
        }
        case IRON_TYPE_PTR:
        case IRON_TYPE_BYREF:
        case IRON_TYPE_SZARRAY:
            return signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, depth + 1);
        case IRON_TYPE_GENERICINST: {
            iron_element_type_t definition_kind;
            iron_element_type_t reference_kind;
            iron_token_t definition_token;
            iron_token_t reference_token;
            iron_u32 definition_count;
            iron_u32 reference_count;
            iron_u32 argument_index;

            if (!IRON_RESULT_OK(iron_sig_read_element_type(definition_reader, &definition_kind)) ||
                !IRON_RESULT_OK(iron_sig_read_element_type(reference_reader, &reference_kind)) ||
                definition_kind != reference_kind || (definition_kind != IRON_TYPE_CLASS && definition_kind != IRON_TYPE_VALUETYPE) ||
                !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(definition_reader, &definition_token)) ||
                !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reference_reader, &reference_token)) ||
                !metadata_type_tokens_equal(definition_metadata, definition_token, reference_metadata, reference_token) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_count)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_count)) || definition_count != reference_count) {
                return IRON_FALSE;
            }

            for (argument_index = 0; argument_index < definition_count; argument_index++) {
                if (!signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        case IRON_TYPE_ARRAY: {
            iron_u32 definition_rank;
            iron_u32 reference_rank;
            iron_u32 definition_count;
            iron_u32 reference_count;
            iron_u32 index;

            if (!signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, depth + 1) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_rank)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_rank)) || definition_rank != reference_rank ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_count)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_count)) || definition_count != reference_count) {
                return IRON_FALSE;
            }
            for (index = 0; index < definition_count; index++) {
                iron_u32 definition_size;
                iron_u32 reference_size;

                if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_size)) ||
                    !IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_size)) || definition_size != reference_size) {
                    return IRON_FALSE;
                }
            }
            if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(definition_reader, &definition_count)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reference_reader, &reference_count)) || definition_count != reference_count) {
                return IRON_FALSE;
            }
            for (index = 0; index < definition_count; index++) {
                iron_i32 definition_bound;
                iron_i32 reference_bound;

                if (!IRON_RESULT_OK(iron_sig_read_compressed_i32(definition_reader, &definition_bound)) ||
                    !IRON_RESULT_OK(iron_sig_read_compressed_i32(reference_reader, &reference_bound)) || definition_bound != reference_bound) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        case IRON_TYPE_FNPTR: {
            iron_call_conv_t definition_calling_convention;
            iron_call_conv_t reference_calling_convention;
            iron_u32 definition_generic_count;
            iron_u32 reference_generic_count;
            iron_u32 definition_param_count;
            iron_u32 reference_param_count;
            iron_u32 param_index;

            if (!IRON_RESULT_OK(iron_sig_read_method_header(definition_reader, &definition_calling_convention, &definition_generic_count, &definition_param_count)) ||
                !IRON_RESULT_OK(iron_sig_read_method_header(reference_reader, &reference_calling_convention, &reference_generic_count, &reference_param_count)) ||
                definition_calling_convention != reference_calling_convention || definition_generic_count != reference_generic_count ||
                definition_param_count != reference_param_count ||
                !signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, depth + 1)) {
                return IRON_FALSE;
            }
            for (param_index = 0; param_index < definition_param_count; param_index++) {
                if (!signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return IRON_TRUE;
        }
        default:
            return IRON_TRUE;
    }
}

static iron_bool signature_type_matches(const iron_metadata_t *definition_metadata,
                                        iron_sig_reader_t *definition_reader,
                                        const iron_signature_type_context_t *definition_type_context,
                                        const iron_metadata_t *reference_metadata,
                                        iron_sig_reader_t *reference_reader)
{
    return signature_type_matches_at_depth(definition_metadata, definition_reader, definition_type_context, reference_metadata, reference_reader, 0);
}

iron_bool iron_signature_matches_member_ref(iron_assembly_t *assembly, const iron_member_ref_row_t *member_ref, const iron_runtime_method_t *method)
{
    iron_assembly_t *definition_assembly;
    iron_method_def_row_t definition_row;
    const iron_u8 *definition_signature;
    const iron_u8 *reference_signature;
    iron_u32 definition_signature_size;
    iron_u32 reference_signature_size;
    iron_sig_reader_t definition_reader;
    iron_sig_reader_t reference_reader;
    iron_call_conv_t definition_calling_convention;
    iron_call_conv_t reference_calling_convention;
    iron_u32 definition_generic_count;
    iron_u32 reference_generic_count;
    iron_u32 definition_param_count;
    iron_u32 reference_param_count;
    iron_u32 param_index;
    iron_result_t result;
    iron_signature_type_context_t type_context;
    const iron_signature_type_context_t *type_context_pointer;

    if (!assembly || !member_ref || !method || member_ref->signature == 0 || !method->declaring_type || !method->declaring_type->module) {
        return IRON_FALSE;
    }

    definition_assembly = method->declaring_type->module->assembly;
    result = iron_metadata_read_row(&definition_assembly->metadata, method->token, &definition_row);
    if (!IRON_RESULT_OK(result) || definition_row.signature == 0) {
        return IRON_FALSE;
    }

    if (!IRON_RESULT_OK(iron_metadata_get_blob(&definition_assembly->metadata, definition_row.signature, &definition_signature, &definition_signature_size)) ||
        !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, member_ref->signature, &reference_signature, &reference_signature_size))) {
        return IRON_FALSE;
    }

    iron_sig_init(&definition_reader, definition_signature, definition_signature_size);
    iron_sig_init(&reference_reader, reference_signature, reference_signature_size);
    type_context_pointer = NULL;

    {
        iron_token_t parent_token;

        parent_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_MEMBER_REF_PARENT, member_ref->class_);
        if (IRON_TOKEN_TABLE(parent_token) == IRON_TABLE_TYPE_SPEC) {
            iron_type_spec_row_t type_spec;

            if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, parent_token, &type_spec)) &&
                IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, type_spec.signature, &type_context.signature, &type_context.signature_size))) {
                type_context.metadata = &assembly->metadata;
                type_context_pointer = &type_context;
            }
        }
    }

    if (!IRON_RESULT_OK(iron_sig_read_method_header(&definition_reader, &definition_calling_convention, &definition_generic_count, &definition_param_count)) ||
        !IRON_RESULT_OK(iron_sig_read_method_header(&reference_reader, &reference_calling_convention, &reference_generic_count, &reference_param_count)) ||
        definition_generic_count != reference_generic_count || definition_param_count != reference_param_count ||
        (definition_calling_convention & (IRON_CALL_HAS_THIS | IRON_CALL_KIND_MASK)) != (reference_calling_convention & (IRON_CALL_HAS_THIS | IRON_CALL_KIND_MASK))) {
        return IRON_FALSE;
    }

    if (!signature_type_matches(&definition_assembly->metadata, &definition_reader, type_context_pointer, &assembly->metadata, &reference_reader)) {
        return IRON_FALSE;
    }

    for (param_index = 0; param_index < definition_param_count; param_index++) {
        if (!signature_type_matches(&definition_assembly->metadata, &definition_reader, type_context_pointer, &assembly->metadata, &reference_reader)) {
            return IRON_FALSE;
        }
    }

    return definition_reader.pos == definition_reader.size && reference_reader.pos == reference_reader.size;
}

static iron_runtime_type_t *resolve_signature_type_at_depth(iron_assembly_t *assembly, iron_sig_reader_t *reader,
                                                            iron_runtime_type_t **type_arguments,
                                                            iron_u32 type_argument_count,
                                                            iron_runtime_type_t **method_arguments,
                                                            iron_u32 method_argument_count,
                                                            iron_element_type_t *out_element_type,
                                                            iron_u32 *out_generic_param_index, iron_u32 depth)
{
    iron_element_type_t element_type;
    iron_result_t result;

    if (depth >= IRON_SIGNATURE_MAX_DEPTH) {
        return NULL;
    }

    result = iron_sig_read_element_type(reader, &element_type);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }

    while (element_type == IRON_TYPE_CMOD_OPT || element_type == IRON_TYPE_CMOD_REQD || element_type == IRON_TYPE_PINNED) {
        iron_token_t modifier_token;

        if (element_type != IRON_TYPE_PINNED) {
            result = iron_sig_read_type_def_or_ref(reader, &modifier_token);
            if (!IRON_RESULT_OK(result)) {
                return NULL;
            }
        }

        result = iron_sig_read_element_type(reader, &element_type);
        if (!IRON_RESULT_OK(result)) {
            return NULL;
        }
    }

    if (out_element_type) {
        *out_element_type = element_type;
    }
    if (out_generic_param_index) {
        *out_generic_param_index = (iron_u32)-1;
    }

    if (iron_element_type_managed_name(element_type)) {
        return iron_domain_primitive_type(assembly->domain, element_type);
    }

    if (element_type == IRON_TYPE_CLASS || element_type == IRON_TYPE_VALUETYPE) {
        iron_token_t type_token;

        result = iron_sig_read_type_def_or_ref(reader, &type_token);
        if (!IRON_RESULT_OK(result)) {
            return NULL;
        }

        return iron_type_resolve_token(assembly->module, type_token);
    }

    if (element_type == IRON_TYPE_SZARRAY) {
        iron_runtime_type_t *array_element;

        array_element = resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1);
        return array_element ? iron_type_make_array(assembly->domain, array_element, 1) : NULL;
    }

    if (element_type == IRON_TYPE_ARRAY) {
        iron_runtime_type_t *array_element;
        iron_u32 rank;
        iron_u32 size_count;
        iron_u32 lower_bound_count;
        iron_u32 index;

        array_element = resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1);
        if (!array_element || !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &rank)) || rank == 0 || rank > IRON_ARRAY_MAX_RANK ||
            !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &size_count)) || size_count > rank) {
            return NULL;
        }

        for (index = 0; index < size_count; index++) {
            iron_u32 size;

            if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &size))) {
                return NULL;
            }
        }

        if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &lower_bound_count)) || lower_bound_count > rank) {
            return NULL;
        }
        for (index = 0; index < lower_bound_count; index++) {
            iron_i32 lower_bound;

            if (!IRON_RESULT_OK(iron_sig_read_compressed_i32(reader, &lower_bound))) {
                return NULL;
            }
        }

        return iron_type_make_mdarray(assembly->domain, array_element, rank);
    }

    if (element_type == IRON_TYPE_PTR || element_type == IRON_TYPE_BYREF) {
        iron_runtime_type_t *pointed_type;

        pointed_type = resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1);
        if (!pointed_type) {
            return NULL;
        }

        return element_type == IRON_TYPE_PTR ? iron_type_make_pointer(assembly->domain, pointed_type) : iron_type_make_byref(assembly->domain, pointed_type);
    }

    if (element_type == IRON_TYPE_FNPTR) {
        iron_call_conv_t calling_convention;
        iron_u32 generic_parameter_count;
        iron_u32 parameter_count;
        iron_u32 parameter_index;

        result = iron_sig_read_method_header(reader, &calling_convention, &generic_parameter_count, &parameter_count);
        if (!IRON_RESULT_OK(result) || !resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1)) {
            return NULL;
        }
        for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
            if (!resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1)) {
                return NULL;
            }
        }

        (void)calling_convention;
        (void)generic_parameter_count;
        return iron_domain_well_known_type(assembly->domain, IRON_WELL_KNOWN_INTPTR);
    }

    if (element_type == IRON_TYPE_VAR || element_type == IRON_TYPE_MVAR) {
        iron_u32 generic_index;

        result = iron_sig_read_compressed_u32(reader, &generic_index);
        if (IRON_RESULT_OK(result) && out_generic_param_index) {
            *out_generic_param_index = generic_index;
        }
        if (IRON_RESULT_OK(result) && element_type == IRON_TYPE_VAR && generic_index < type_argument_count) {
            return type_arguments[generic_index];
        }
        if (IRON_RESULT_OK(result) && element_type == IRON_TYPE_MVAR && generic_index < method_argument_count) {
            return method_arguments[generic_index];
        }
        return NULL;
    }

    if (element_type == IRON_TYPE_GENERICINST) {
        iron_element_type_t definition_kind;
        iron_token_t definition_token;
        iron_runtime_type_t *definition;
        iron_runtime_type_t **generic_arguments;
        iron_runtime_type_t *instance;
        iron_u32 generic_argument_count;
        iron_u32 generic_index;

        result = iron_sig_read_element_type(reader, &definition_kind);
        if (!IRON_RESULT_OK(result) || (definition_kind != IRON_TYPE_CLASS && definition_kind != IRON_TYPE_VALUETYPE) ||
            !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reader, &definition_token))) {
            return NULL;
        }

        definition = iron_type_resolve_token(assembly->module, definition_token);
        result = iron_sig_read_compressed_u32(reader, &generic_argument_count);
        if (!definition || !IRON_RESULT_OK(result) || generic_argument_count == 0) {
            return NULL;
        }

        generic_arguments = (iron_runtime_type_t **)iron_alloc(assembly->allocator, generic_argument_count * sizeof(iron_runtime_type_t *));
        if (!generic_arguments) {
            return NULL;
        }

        for (generic_index = 0; generic_index < generic_argument_count; generic_index++) {
            generic_arguments[generic_index] = resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL, depth + 1);
            if (!generic_arguments[generic_index]) {
                iron_free(assembly->allocator, generic_arguments, generic_argument_count * sizeof(iron_runtime_type_t *));
                return NULL;
            }
        }

        instance = iron_type_make_generic(assembly->domain, definition, generic_arguments, generic_argument_count);
        iron_free(assembly->allocator, generic_arguments, generic_argument_count * sizeof(iron_runtime_type_t *));
        return instance;
    }

    return NULL;
}

iron_runtime_type_t *iron_signature_resolve_type(iron_assembly_t *assembly,
                                                   iron_sig_reader_t *reader,
                                                   iron_runtime_type_t **type_arguments,
                                                   iron_u32 type_argument_count,
                                                   iron_runtime_type_t **method_arguments,
                                                   iron_u32 method_argument_count,
                                                   iron_element_type_t *out_element_type,
                                                   iron_u32 *out_generic_param_index)
{
    return resolve_signature_type_at_depth(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, out_element_type, out_generic_param_index, 0);
}

iron_runtime_type_t *iron_type_spec_resolve_definition(iron_assembly_t *assembly, iron_token_t token)
{
    iron_type_spec_row_t type_spec;
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_element_type_t element_type;
    iron_token_t definition_token;
    iron_result_t result;

    result = iron_metadata_read_row(&assembly->metadata, token, &type_spec);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }

    result = iron_metadata_get_blob(&assembly->metadata, type_spec.signature, &signature, &signature_size);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }

    iron_sig_init(&reader, signature, signature_size);
    result = iron_sig_read_element_type(&reader, &element_type);
    if (!IRON_RESULT_OK(result) || element_type != IRON_TYPE_GENERICINST) {
        return NULL;
    }

    result = iron_sig_read_element_type(&reader, &element_type);
    if (!IRON_RESULT_OK(result) || (element_type != IRON_TYPE_CLASS && element_type != IRON_TYPE_VALUETYPE)) {
        return NULL;
    }

    result = iron_sig_read_type_def_or_ref(&reader, &definition_token);
    if (!IRON_RESULT_OK(result)) {
        return NULL;
    }

    return iron_type_resolve_token(assembly->module, definition_token);
}

iron_runtime_type_t *iron_type_spec_resolve_in_context(iron_assembly_t *assembly,
                                                      iron_token_t token,
                                                      iron_runtime_type_t **type_arguments,
                                                      iron_u32 type_argument_count,
                                                      iron_runtime_type_t **method_arguments,
                                                      iron_u32 method_argument_count)
{
    iron_type_spec_row_t type_spec;
    const iron_u8 *signature;
    iron_u32 signature_size;
    iron_sig_reader_t reader;
    iron_result_t result;

    if (!assembly || IRON_TOKEN_TABLE(token) != IRON_TABLE_TYPE_SPEC) {
        return NULL;
    }

    result = iron_metadata_read_row(&assembly->metadata, token, &type_spec);
    if (!IRON_RESULT_OK(result) || !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, type_spec.signature, &signature, &signature_size))) {
        return NULL;
    }

    iron_sig_init(&reader, signature, signature_size);
    return iron_signature_resolve_type(assembly, &reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL);
}

iron_runtime_type_t *iron_type_spec_resolve(iron_assembly_t *assembly,
                                                        iron_token_t token,
                                                        iron_runtime_type_t **type_arguments,
                                                        iron_u32 type_argument_count)
{
    return iron_type_spec_resolve_in_context(assembly, token, type_arguments, type_argument_count, NULL, 0);
}
