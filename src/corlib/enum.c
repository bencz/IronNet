/*
 * IronNet CLR Interpreter
 * enum.c - System.Enum internal calls
 *
 * The managed Enum (corlib/System/Enum.cs) parses, formats and compares; these calls only read the literal fields of
 * an enum type, the bits of a boxed enum and box new values. Values travel as ulong zero-extended from the underlying
 * type, the form in which .NET's Enum sorts and compares them.
 */

#include "iron/corlib.h"
#include "iron/exec.h"
#include "iron/runtime.h"
#include <string.h>

static iron_bool is_integral_element_type(iron_element_type_t element_type)
{
    return element_type == IRON_TYPE_BOOLEAN || element_type == IRON_TYPE_CHAR || element_type == IRON_TYPE_I1 || element_type == IRON_TYPE_U1 ||
           element_type == IRON_TYPE_I2 || element_type == IRON_TYPE_U2 || element_type == IRON_TYPE_I4 || element_type == IRON_TYPE_U4 ||
           element_type == IRON_TYPE_I8 || element_type == IRON_TYPE_U8;
}

static iron_u64 storage_bits(const void *storage, iron_element_type_t element_type)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1: {
            iron_u8 value;

            memcpy(&value, storage, sizeof(value));
            return value;
        }

        case IRON_TYPE_CHAR:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2: {
            iron_u16 value;

            memcpy(&value, storage, sizeof(value));
            return value;
        }

        case IRON_TYPE_I4:
        case IRON_TYPE_U4: {
            iron_u32 value;

            memcpy(&value, storage, sizeof(value));
            return value;
        }

        case IRON_TYPE_I8:
        case IRON_TYPE_U8: {
            iron_u64 value;

            memcpy(&value, storage, sizeof(value));
            return value;
        }

        default:
            return 0;
    }
}

static iron_u64 constant_bits(const iron_runtime_field_t *field)
{
    switch (field->constant_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1:
            return (iron_u8)field->constant_value.i32;

        case IRON_TYPE_CHAR:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2:
            return (iron_u16)field->constant_value.i32;

        case IRON_TYPE_I4:
        case IRON_TYPE_U4:
            return (iron_u32)field->constant_value.i32;

        case IRON_TYPE_I8:
        case IRON_TYPE_U8:
            return (iron_u64)field->constant_value.i64;

        default:
            return 0;
    }
}

static void write_storage_bits(void *storage, iron_element_type_t element_type, iron_u64 bits)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1: {
            iron_u8 value;

            value = (iron_u8)bits;
            memcpy(storage, &value, sizeof(value));
            break;
        }

        case IRON_TYPE_CHAR:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2: {
            iron_u16 value;

            value = (iron_u16)bits;
            memcpy(storage, &value, sizeof(value));
            break;
        }

        case IRON_TYPE_I4:
        case IRON_TYPE_U4: {
            iron_u32 value;

            value = (iron_u32)bits;
            memcpy(storage, &value, sizeof(value));
            break;
        }

        case IRON_TYPE_I8:
        case IRON_TYPE_U8: {
            iron_u64 value;

            value = bits;
            memcpy(storage, &value, sizeof(value));
            break;
        }

        default:
            break;
    }
}

static iron_u32 collect_enum_fields(iron_runtime_type_t *enum_type, iron_runtime_field_t **fields)
{
    iron_u32 count;
    iron_u32 field_index;

    count = 0;
    for (field_index = 0; field_index < enum_type->field_count; field_index++) {
        iron_runtime_field_t *field;

        field = enum_type->fields[field_index];
        if (field && (field->attrs & IRON_FIELD_STATIC) != 0 && (field->attrs & IRON_FIELD_LITERAL) != 0 && field->has_constant &&
            is_integral_element_type(field->constant_type)) {
            if (fields) {
                fields[count] = field;
            }
            count++;
        }
    }

    return count;
}

static iron_bool enum_has_flags_attribute(iron_runtime_type_t *enum_type)
{
    iron_assembly_t *assembly;
    iron_u32 attribute_count;
    iron_u32 attribute_index;
    iron_u32 parent_key;

    if (!enum_type || !enum_type->module || !enum_type->module->assembly) {
        return IRON_FALSE;
    }

    assembly = enum_type->module->assembly;
    if (!iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_CUSTOM_ATTRIBUTE, enum_type->token, &parent_key)) {
        return IRON_FALSE;
    }
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_CUSTOM_ATTRIBUTE, parent_key, &attribute_index, &attribute_count);
    for (; attribute_index < attribute_count; attribute_index++) {
        iron_custom_attribute_row_t row;
        iron_token_t parent_token;
        iron_token_t constructor_token;
        iron_runtime_method_t *constructor;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_CUSTOM_ATTRIBUTE, attribute_index), &row))) {
            continue;
        }

        parent_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_HAS_CUSTOM_ATTRIBUTE, row.parent);
        if (parent_token != enum_type->token) {
            continue;
        }

        constructor_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_CUSTOM_ATTRIBUTE_TYPE, row.type);
        constructor = iron_method_resolve_token(enum_type->module, constructor_token);
        if (constructor && iron_type_is_well_known(constructor->declaring_type, IRON_WELL_KNOWN_FLAGS_ATTRIBUTE)) {
            return IRON_TRUE;
        }
    }

    return IRON_FALSE;
}

static iron_runtime_type_t *enum_type_argument(iron_stack_value_t *argument)
{
    iron_runtime_type_t *type;

    type = (iron_runtime_type_t *)iron_corlib_object_argument(argument);
    return type && type->kind == IRON_KIND_ENUM && is_integral_element_type(type->element_type) ? type : NULL;
}

/* Enum.GetEnumRawValues(Type): the literal values in metadata order, as ulong[]. */
iron_result_t icall_Enum_GetEnumRawValues(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_type_t *enum_type;
    iron_runtime_field_t **fields;
    iron_u32 count;
    iron_size bytes;
    void *array;
    iron_u8 *elements;
    iron_u32 index;

    enum_type = args && arg_count >= 1 ? enum_type_argument(&args[0]) : NULL;
    if (!result || !enum_type) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.GetEnumRawValues requires an enum Type and a result slot");
    }

    count = collect_enum_fields(enum_type, NULL);
    fields = NULL;
    if (count != 0) {
        if (!iron_size_mul_add(count, sizeof(iron_runtime_field_t *), 0, &bytes)) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Too many enum fields");
        }
        fields = (iron_runtime_field_t **)iron_alloc(ctx->allocator, bytes);
        if (!fields) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the enum field list");
        }
        collect_enum_fields(enum_type, fields);
    }

    array = iron_gc_alloc_array_raw(&ctx->gc, iron_domain_primitive_type(ctx->domain, IRON_TYPE_U8), sizeof(iron_u64), count);
    if (array) {
        elements = (iron_u8 *)iron_array_get_data(array);
        for (index = 0; index < count; index++) {
            iron_u64 bits;

            bits = constant_bits(fields[index]);
            memcpy(elements + (iron_size)index * sizeof(iron_u64), &bits, sizeof(bits));
        }
    }
    if (fields) {
        iron_free(ctx->allocator, fields, (iron_size)count * sizeof(iron_runtime_field_t *));
    }
    if (!array) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the enum value array");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = array;
    return IRON_SUCCESS;
}

/* Enum.GetEnumRawNames(Type): the literal names in metadata order. */
iron_result_t icall_Enum_GetEnumRawNames(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_type_t *enum_type;
    iron_u32 count;
    iron_u32 field_index;
    iron_u32 index;
    void *array;
    void **elements;
    iron_gc_handle_t *array_handle;

    enum_type = args && arg_count >= 1 ? enum_type_argument(&args[0]) : NULL;
    if (!result || !enum_type) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.GetEnumRawNames requires an enum Type and a result slot");
    }

    count = collect_enum_fields(enum_type, NULL);
    array = iron_gc_alloc_array_raw(&ctx->gc, iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_STRING), sizeof(void *), count);
    array_handle = array ? iron_gc_handle_alloc(&ctx->gc, array, IRON_GC_HANDLE_NORMAL) : NULL;
    if (!array_handle) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the enum name array");
    }

    /* The names allocate: the array stays rooted by its handle and is read back from it after each allocation. */
    index = 0;
    for (field_index = 0; field_index < enum_type->field_count && index < count; field_index++) {
        iron_runtime_field_t *field;
        void *name;

        field = enum_type->fields[field_index];
        if (!field || (field->attrs & IRON_FIELD_STATIC) == 0 || (field->attrs & IRON_FIELD_LITERAL) == 0 || !field->has_constant ||
            !is_integral_element_type(field->constant_type)) {
            continue;
        }

        name = iron_string_new_utf8(ctx, field->name ? field->name : "");
        if (!name) {
            iron_gc_handle_free(&ctx->gc, array_handle);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate an enum name");
        }
        array = iron_gc_handle_get_target(array_handle);
        elements = (void **)iron_array_get_data(array);
        elements[index] = name;
        iron_gc_write_barrier(array, &elements[index], name);
        index++;
    }

    array = iron_gc_handle_get_target(array_handle);
    iron_gc_handle_free(&ctx->gc, array_handle);
    result->type = IRON_VAL_OBJ;
    result->value.obj = array;
    return IRON_SUCCESS;
}

/* Enum.HasFlagsAttributeCore(Type) */
iron_result_t icall_Enum_HasFlagsAttributeCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_type_t *enum_type;

    (void)ctx;
    enum_type = args && arg_count >= 1 ? enum_type_argument(&args[0]) : NULL;
    if (!result || !enum_type) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.HasFlagsAttributeCore requires an enum Type and a result slot");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = enum_has_flags_attribute(enum_type) ? 1 : 0;
    return IRON_SUCCESS;
}

/* Enum.GetRawValue(): the bits of this boxed enum, zero-extended from its underlying type. */
iron_result_t icall_Enum_GetRawValue(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *value;
    iron_runtime_type_t *enum_type;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.GetRawValue requires this and a result slot");
    }

    value = iron_corlib_object_argument(&args[0]);
    enum_type = value ? iron_managed_reference_get_type(ctx->domain, value) : NULL;
    if (!enum_type || enum_type->kind != IRON_KIND_ENUM) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.GetRawValue requires a boxed enum value");
    }

    result->type = IRON_VAL_I64;
    result->value.i64 = (iron_i64)storage_bits(value, enum_type->element_type);
    return IRON_SUCCESS;
}

/* Enum.InternalBoxEnum(Type enumType, long value): a boxed enumType holding the low bits of value. */
iron_result_t icall_Enum_InternalBoxEnum(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_type_t *enum_type;
    iron_u8 storage[sizeof(iron_u64)];
    void *boxed;

    enum_type = args && arg_count >= 2 ? enum_type_argument(&args[0]) : NULL;
    if (!result || !enum_type) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Enum.InternalBoxEnum requires an enum Type, a value and a result slot");
    }

    memset(storage, 0, sizeof(storage));
    write_storage_bits(storage, enum_type->element_type, (iron_u64)args[1].value.i64);
    if (!iron_box_storage_value(ctx, enum_type, storage, &boxed) || !boxed) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to box an enum value");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = boxed;
    return IRON_SUCCESS;
}
