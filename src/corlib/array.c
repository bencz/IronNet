/*
 * IronNet CLR Interpreter
 * corlib/array.c - System.Array internal calls
 */

#include "iron/corlib.h"
#include "iron/exec.h"
#include <limits.h>
#include <string.h>

/* .NET's InvalidCast_StoreArrayElement. */
#define ARRAY_STORE_MESSAGE "Object cannot be stored in an array of this type."

/* ============================================================================
 * System.Array Internal Calls
 * ============================================================================ */

static iron_result_t get_array_indices(void *array,
                                       iron_stack_value_t *args,
                                       iron_u32 first_index,
                                       iron_u32 argument_count,
                                       iron_i32 *indices,
                                       iron_u32 *index_count)
{
    iron_u32 rank;
    iron_u32 index;

    if (!array || !args || !indices || !index_count) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array index arguments");
    }

    rank = iron_array_get_rank(array);
    if (rank == 0 || rank > IRON_ARRAY_MAX_RANK || first_index > argument_count) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array rank");
    }

    if (argument_count - first_index == 1 && args[first_index].type == IRON_VAL_OBJ) {
        void *index_array;
        iron_runtime_type_t *index_element_type;

        index_array = args[first_index].value.obj;
        if (!index_array) {
            return IRON_ERROR(IRON_ERR_ARGUMENT_NULL, "Value cannot be null. Parameter name: indices");
        }

        index_element_type = iron_array_get_element_type(index_array);
        if (!index_element_type || index_element_type->element_type != IRON_TYPE_I4 || iron_array_get_rank(index_array) != 1 || iron_array_get_length(index_array) != rank) {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "The number of indices must match the array rank");
        }

        iron_memcpy(indices, iron_array_get_const_data(index_array), (iron_size)rank * sizeof(iron_i32));
        *index_count = rank;
        return IRON_SUCCESS;
    }

    if (argument_count - first_index != rank) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "The number of indices must match the array rank");
    }

    for (index = 0; index < rank; index++) {
        if (args[first_index + index].type != IRON_VAL_I32) {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array indices must be Int32 values");
        }
        indices[index] = args[first_index + index].value.i32;
    }

    *index_count = rank;
    return IRON_SUCCESS;
}

static iron_result_t get_array_element_storage(void *array,
                                               iron_stack_value_t *args,
                                               iron_u32 first_index,
                                               iron_u32 argument_count,
                                               iron_runtime_type_t **element_type,
                                               void **storage)
{
    iron_i32 indices[IRON_ARRAY_MAX_RANK];
    iron_u32 index_count = 0;
    iron_size offset;
    iron_result_t result;

    result = get_array_indices(array, args, first_index, argument_count, indices, &index_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    if (!iron_array_get_element_offset(array, indices, index_count, &offset)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Index was outside the bounds of the array.");
    }

    *element_type = iron_array_get_element_type(array);
    if (!*element_type) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Array has no element type");
    }
    *storage = (iron_u8 *)iron_array_get_data(array) + offset;
    return IRON_SUCCESS;
}

iron_result_t icall_Array_get_Length(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *arr;
    
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.Length requires 'this'");
    }
    
    arr = args[0].value.obj;
    if (!arr) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }
    
    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)iron_array_get_length(arr);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Array_get_Rank(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.Rank requires 'this'");
    }

    if (!args[0].value.obj) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }
    
    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)iron_array_get_rank(args[0].value.obj);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Array_GetLength(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_i32 dimension;
    iron_u32 length;

    (void)ctx;
    if (!args || arg_count != 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.GetLength requires this and a dimension");
    }
    if (!args[0].value.obj) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    dimension = args[1].value.i32;
    if (args[1].type != IRON_VAL_I32 || dimension < 0 || !iron_array_get_dimension_length(args[0].value.obj, (iron_u32)dimension, &length)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Index was outside the bounds of the array.");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)length;
    return IRON_SUCCESS;
}

iron_result_t icall_Array_GetLowerBound(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_i32 dimension;
    iron_i32 lower_bound;

    (void)ctx;
    if (!args || arg_count != 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.GetLowerBound requires this and a dimension");
    }
    if (!args[0].value.obj) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    dimension = args[1].value.i32;
    if (args[1].type != IRON_VAL_I32 || dimension < 0 || !iron_array_get_lower_bound(args[0].value.obj, (iron_u32)dimension, &lower_bound)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Index was outside the bounds of the array.");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = lower_bound;
    return IRON_SUCCESS;
}

iron_result_t icall_Array_GetUpperBound(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_i32 dimension;
    iron_i32 lower_bound;
    iron_u32 length;

    (void)ctx;
    if (!args || arg_count != 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.GetUpperBound requires this and a dimension");
    }
    if (!args[0].value.obj) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    dimension = args[1].value.i32;
    if (args[1].type != IRON_VAL_I32 || dimension < 0 ||
        !iron_array_get_lower_bound(args[0].value.obj, (iron_u32)dimension, &lower_bound) ||
        !iron_array_get_dimension_length(args[0].value.obj, (iron_u32)dimension, &length)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Index was outside the bounds of the array.");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)((iron_i64)lower_bound + (iron_i64)length - 1);
    return IRON_SUCCESS;
}

iron_result_t icall_Array_Copy(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *src_arr;
    void *dst_arr;
    iron_i32 src_index;
    iron_i32 dst_index;
    iron_i32 length;
    iron_u32 src_len;
    iron_u32 dst_len;
    iron_i32 src_lower_bound;
    iron_i32 dst_lower_bound;
    iron_i64 src_offset;
    iron_i64 dst_offset;
    iron_runtime_type_t *src_element_type;
    iron_runtime_type_t *dst_element_type;
    iron_size src_element_size;
    iron_size dst_element_size;
    iron_size copy_size;
    iron_bool src_is_reference;
    iron_bool dst_is_reference;
    iron_u32 element_index;

    (void)result;

    /* Array.CopyCore(source, sourceIndex, destination, destinationIndex, length): the managed Array.Copy has
     * validated the arguments with .NET's messages; the checks below only keep the copy in bounds. */
    if (arg_count != 5) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.CopyCore requires 5 arguments");
    }
    src_arr = args[0].value.obj;
    src_index = args[1].value.i32;
    dst_arr = args[2].value.obj;
    dst_index = args[3].value.i32;
    length = args[4].value.i32;

    if (!src_arr || !dst_arr) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_NULL, "Source and destination arrays cannot be null");
    }
    if (iron_array_get_rank(src_arr) != iron_array_get_rank(dst_arr)) {
        return IRON_ERROR(IRON_ERR_ARRAY_RANK, "Source and destination arrays must have the same rank");
    }
    if (length < 0) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "Length must be non-negative");
    }

    if (!iron_array_get_lower_bound(src_arr, 0, &src_lower_bound) || !iron_array_get_lower_bound(dst_arr, 0, &dst_lower_bound)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array bounds");
    }
    src_offset = (iron_i64)src_index - src_lower_bound;
    dst_offset = (iron_i64)dst_index - dst_lower_bound;
    if (src_offset < 0 || dst_offset < 0) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "Array indices cannot precede their lower bounds");
    }

    src_len = iron_array_get_length(src_arr);
    dst_len = iron_array_get_length(dst_arr);
    if (src_offset > src_len || dst_offset > dst_len || length > (iron_i64)src_len - src_offset || length > (iron_i64)dst_len - dst_offset) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "The copy range exceeds the array bounds");
    }

    src_element_type = iron_array_get_element_type(src_arr);
    dst_element_type = iron_array_get_element_type(dst_arr);
    src_element_size = iron_array_get_element_size(src_arr);
    dst_element_size = iron_array_get_element_size(dst_arr);
    src_is_reference = src_element_type && iron_type_is_managed_reference(src_element_type);
    dst_is_reference = dst_element_type && iron_type_is_managed_reference(dst_element_type);
    if (src_is_reference != dst_is_reference) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.CopyCore requires both or neither element type to be a reference");
    }

    if (!src_is_reference) {
        iron_u8 *destination;
        const iron_u8 *source;

        /* Same type, an enum and its underlying type, or integers of one size (Array.Copy chose a raw copy). */
        if (src_element_size != dst_element_size) {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.CopyCore requires elements of one size");
        }

        source = (const iron_u8 *)iron_array_get_const_data(src_arr) + (iron_size)src_offset * src_element_size;
        destination = (iron_u8 *)iron_array_get_data(dst_arr) + (iron_size)dst_offset * dst_element_size;
        copy_size = src_element_size * (iron_size)(iron_u32)length;
        iron_memmove(destination, source, copy_size);
        return IRON_SUCCESS;
    }

    {
        void **source;
        void **destination;

        source = (void **)iron_array_get_data(src_arr) + (iron_size)src_offset;
        destination = (void **)iron_array_get_data(dst_arr) + (iron_size)dst_offset;

        if (src_arr == dst_arr) {
            copy_size = sizeof(void *) * (iron_size)(iron_u32)length;
            iron_memmove(destination, source, copy_size);
            for (element_index = 0; element_index < (iron_u32)length; element_index++) {
                iron_gc_write_barrier(dst_arr, &destination[element_index], destination[element_index]);
            }
        } else {
            for (element_index = 0; element_index < (iron_u32)length; element_index++) {
                /* Array.Copy can fail after copying a compatible prefix when narrowing references. */
                if (source[element_index] && dst_element_type && !iron_managed_reference_is_assignable(ctx->domain, source[element_index], dst_element_type)) {
                    iron_thread_context_t *thread = iron_exec_get_current_thread(ctx);

                    if (!thread) {
                        return IRON_ERROR(IRON_ERR_INVALID_CAST, "The destination array cannot store a source element");
                    }
                    iron_throw_cast_failure(thread, iron_managed_reference_get_type(ctx->domain, source[element_index]), dst_element_type);
                    return IRON_ERROR(IRON_ERR_EXCEPTION, "Array.Copy could not cast an element");
                }

                destination[element_index] = source[element_index];
                iron_gc_write_barrier(dst_arr, &destination[element_index], destination[element_index]);
            }
        }
    }

    return IRON_SUCCESS;
}

iron_result_t icall_Array_Clear(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *array;
    iron_i32 index;
    iron_i32 length;
    iron_u32 array_length;
    iron_i32 lower_bound;
    iron_i64 offset;
    iron_size element_size;
    iron_u8 *destination;

    (void)ctx;
    (void)result;

    if (arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.Clear requires array, index, and length");
    }

    array = args[0].value.obj;
    index = args[1].value.i32;
    length = args[2].value.i32;
    if (!array) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_NULL, "Value cannot be null. Parameter name: array");
    }

    array_length = iron_array_get_length(array);
    if (!iron_array_get_lower_bound(array, 0, &lower_bound)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Invalid array bounds");
    }

    offset = (iron_i64)index - lower_bound;
    if (offset < 0 || offset > array_length || length < 0 || length > (iron_i64)array_length - offset) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "The clear range exceeds the array bounds");
    }

    element_size = iron_array_get_element_size(array);
    destination = (iron_u8 *)iron_array_get_data(array) + (iron_size)offset * element_size;
    iron_memset(destination, 0, (iron_size)(iron_u32)length * element_size);
    return IRON_SUCCESS;
}

iron_result_t icall_Array_GetValue(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *arr;
    iron_runtime_type_t *element_type;
    void *element_storage = NULL;
    iron_result_t storage_result;

    if (arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.GetValue requires this and indices");
    }

    arr = args[0].value.obj;
    if (!arr) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    storage_result = get_array_element_storage(arr, args, 1, arg_count, &element_type, &element_storage);
    if (!IRON_RESULT_OK(storage_result)) {
        return storage_result;
    }

    result->type = IRON_VAL_OBJ;
    if (!iron_type_is_managed_reference(element_type)) {
        if (!iron_box_storage_value(ctx, element_type, element_storage, &result->value.obj)) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to box array element");
        }
    } else {
        iron_memcpy(&result->value.obj, element_storage, sizeof(result->value.obj));
    }

    return IRON_SUCCESS;
}

/* The primitive widenings of Array.SetValue and Array.Copy, as .NET's PrimitiveWidenTable: for each source element type
 * (index), the bit set of the element types (bit = element type) it widens to without loss of range. */
static iron_u32 primitive_widen_mask(iron_element_type_t source)
{
    switch (source) {
        case IRON_TYPE_BOOLEAN:
            return 0x0004u;
        case IRON_TYPE_CHAR:
            return 0x3F88u;
        case IRON_TYPE_I1:
            return 0x3550u;
        case IRON_TYPE_U1:
            return 0x3FE8u;
        case IRON_TYPE_I2:
            return 0x3540u;
        case IRON_TYPE_U2:
            return 0x3F88u;
        case IRON_TYPE_I4:
            return 0x3500u;
        case IRON_TYPE_U4:
            return 0x3E00u;
        case IRON_TYPE_I8:
            return 0x3400u;
        case IRON_TYPE_U8:
            return 0x3800u;
        case IRON_TYPE_R4:
            return 0x3000u;
        case IRON_TYPE_R8:
            return 0x2000u;
        default:
            return 0;
    }
}

static iron_bool primitive_can_widen(iron_element_type_t source, iron_element_type_t target)
{
    return target < 32 && (primitive_widen_mask(source) & (1u << target)) != 0;
}

/* Array.CanPrimitiveWiden(Type source, Type destination), for Array.Copy's choice between widening and mismatch. */
iron_result_t icall_Array_CanPrimitiveWiden(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_runtime_type_t *source;
    const iron_runtime_type_t *destination;

    (void)ctx;
    if (!args || arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.CanPrimitiveWiden requires two types");
    }
    source = (const iron_runtime_type_t *)args[0].value.obj;
    destination = (const iron_runtime_type_t *)args[1].value.obj;
    result->type = IRON_VAL_I32;
    result->value.i32 = source && destination && source->kind != IRON_KIND_ENUM && destination->kind != IRON_KIND_ENUM &&
                        iron_element_type_is_primitive(source->element_type) && iron_element_type_is_primitive(destination->element_type) &&
                        primitive_can_widen(source->element_type, destination->element_type);
    return IRON_SUCCESS;
}

/* Converts the primitive at source (of type source_type) into target (of type target_type); the conversion must be one
 * primitive_can_widen allows. */
static void primitive_widen(const void *source, iron_element_type_t source_type, void *target, iron_element_type_t target_type)
{
    iron_i64 signed_value = 0;
    iron_u64 unsigned_value = 0;
    double float_value = 0.0;
    iron_bool is_float = IRON_FALSE;
    iron_bool is_unsigned = IRON_FALSE;

    switch (source_type) {
        case IRON_TYPE_I1: {
            iron_i8 v;
            memcpy(&v, source, sizeof(v));
            signed_value = v;
            break;
        }
        case IRON_TYPE_U1:
        case IRON_TYPE_BOOLEAN: {
            iron_u8 v;
            memcpy(&v, source, sizeof(v));
            unsigned_value = v;
            is_unsigned = IRON_TRUE;
            break;
        }
        case IRON_TYPE_I2: {
            iron_i16 v;
            memcpy(&v, source, sizeof(v));
            signed_value = v;
            break;
        }
        case IRON_TYPE_U2:
        case IRON_TYPE_CHAR: {
            iron_u16 v;
            memcpy(&v, source, sizeof(v));
            unsigned_value = v;
            is_unsigned = IRON_TRUE;
            break;
        }
        case IRON_TYPE_I4: {
            iron_i32 v;
            memcpy(&v, source, sizeof(v));
            signed_value = v;
            break;
        }
        case IRON_TYPE_U4: {
            iron_u32 v;
            memcpy(&v, source, sizeof(v));
            unsigned_value = v;
            is_unsigned = IRON_TRUE;
            break;
        }
        case IRON_TYPE_I8:
            memcpy(&signed_value, source, sizeof(signed_value));
            break;
        case IRON_TYPE_U8:
            memcpy(&unsigned_value, source, sizeof(unsigned_value));
            is_unsigned = IRON_TRUE;
            break;
        case IRON_TYPE_R4: {
            float v;
            memcpy(&v, source, sizeof(v));
            float_value = v;
            is_float = IRON_TRUE;
            break;
        }
        default:
            memcpy(&float_value, source, sizeof(float_value));
            is_float = IRON_TRUE;
            break;
    }
    if (is_unsigned) {
        signed_value = (iron_i64)unsigned_value;
    } else if (!is_float) {
        unsigned_value = (iron_u64)signed_value;
    }

    switch (target_type) {
        case IRON_TYPE_I2:
        case IRON_TYPE_U2:
        case IRON_TYPE_CHAR: {
            iron_u16 v = (iron_u16)unsigned_value;
            memcpy(target, &v, sizeof(v));
            break;
        }
        case IRON_TYPE_U1: {
            iron_u8 v = (iron_u8)unsigned_value;
            memcpy(target, &v, sizeof(v));
            break;
        }
        case IRON_TYPE_I4:
        case IRON_TYPE_U4: {
            iron_u32 v = (iron_u32)unsigned_value;
            memcpy(target, &v, sizeof(v));
            break;
        }
        case IRON_TYPE_I8:
        case IRON_TYPE_U8:
            memcpy(target, &unsigned_value, sizeof(unsigned_value));
            break;
        case IRON_TYPE_R4: {
            float v = is_float ? (float)float_value : is_unsigned ? (float)unsigned_value : (float)signed_value;
            memcpy(target, &v, sizeof(v));
            break;
        }
        case IRON_TYPE_R8: {
            double v = is_float ? float_value : is_unsigned ? (double)unsigned_value : (double)signed_value;
            memcpy(target, &v, sizeof(v));
            break;
        }
        default:
            break;
    }
}

iron_result_t icall_Array_SetValue(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *arr;
    void *value;
    iron_runtime_type_t *element_type;
    void *element_storage = NULL;
    iron_result_t storage_result;

    if (arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.SetValue requires this, a value, and indices");
    }

    arr = args[0].value.obj;
    value = args[1].value.obj;
    if (!arr) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    storage_result = get_array_element_storage(arr, args, 2, arg_count, &element_type, &element_storage);
    if (!IRON_RESULT_OK(storage_result)) {
        return storage_result;
    }

    if (!value) {
        iron_memset(element_storage, 0, iron_array_get_element_size(arr));
    } else if (iron_type_nullable_argument(element_type)) {
        iron_stack_value_t nullable_value;

        storage_result = iron_nullable_unbox(ctx, element_type, value, &nullable_value);
        if (!IRON_RESULT_OK(storage_result)) {
            return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
        }
        if (!iron_stack_value_store_to_storage(arr, element_storage, element_type, &nullable_value)) {
            return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
        }
    } else if (!iron_type_is_managed_reference(element_type)) {
        iron_runtime_type_t *value_type;
        void *unboxed;

        /* .NET's Array.InternalSetValue: the exact type is stored as is; a primitive (or an enum, as its underlying
         * primitive) is widened into a primitive element; any other value cannot be stored. */
        value_type = iron_managed_reference_get_type(ctx->domain, value);
        if (value_type == element_type) {
            unboxed = iron_gc_unbox(value, element_type);
            if (!unboxed) {
                return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
            }
            iron_memcpy(element_storage, unboxed, iron_array_get_element_size(arr));
        } else if (value_type && element_type->kind != IRON_KIND_ENUM && iron_element_type_is_primitive(element_type->element_type) &&
                   iron_element_type_is_primitive(value_type->element_type)) {
            unboxed = iron_gc_unbox(value, value_type);
            if (!unboxed) {
                return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
            }
            if (value_type->element_type == element_type->element_type) {
                iron_memcpy(element_storage, unboxed, iron_array_get_element_size(arr));
            } else if (primitive_can_widen(value_type->element_type, element_type->element_type)) {
                primitive_widen(unboxed, value_type->element_type, element_storage, element_type->element_type);
            } else {
                return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT,
                                  "Cannot widen from source type to target type either because the source type is a not a primitive type or the conversion cannot be accomplished.");
            }
        } else {
            return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
        }
    } else {
        if (value && !iron_managed_reference_is_assignable(ctx->domain, value, element_type)) {
            return IRON_ERROR(IRON_ERR_INVALID_CAST, ARRAY_STORE_MESSAGE);
        }
        iron_gc_write_barrier(arr, (void **)element_storage, value);
    }

    if (result) {
        result->type = IRON_VAL_VOID;
    }

    return IRON_SUCCESS;
}

/* Array.CreateInstanceCore(Type elementType, int[] lengths, int[] lowerBounds): the array, with zero lower bounds when
 * lowerBounds is null, or null when the element type cannot have arrays; Array.CreateInstance checks for null arguments. */
iron_result_t icall_Array_CreateInstanceCore(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_runtime_type_t *element_type;
    iron_runtime_type_t *array_type;
    void *length_array;
    void *lower_bound_array;
    const iron_i32 *managed_lengths;
    const iron_i32 *managed_lower_bounds;
    iron_u32 lengths[IRON_ARRAY_MAX_RANK];
    iron_i32 lower_bounds[IRON_ARRAY_MAX_RANK];
    iron_u32 rank;
    iron_u32 dimension;
    void *array;

    if (!ctx || !args || !result || arg_count != 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array.CreateInstance requires an element type and array bounds");
    }

    element_type = (iron_runtime_type_t *)args[0].value.obj;
    length_array = args[1].value.obj;
    lower_bound_array = args[2].value.obj;
    if (!element_type || !length_array) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_NULL, "Array creation arguments cannot be null");
    }
    if (!iron_domain_is_type_descriptor(ctx->domain, element_type) || element_type->kind == IRON_KIND_POINTER) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "The element type cannot be used to create an array");
    }

    if (iron_array_get_rank(length_array) != 1 || !iron_array_get_element_type(length_array) || iron_array_get_element_type(length_array)->element_type != IRON_TYPE_I4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array lengths must be a one-dimensional Int32 array");
    }

    rank = iron_array_get_length(length_array);
    if (rank == 0 || rank > IRON_ARRAY_MAX_RANK) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array rank must be between one and thirty-two");
    }
    if (lower_bound_array && (iron_array_get_rank(lower_bound_array) != 1 || iron_array_get_length(lower_bound_array) != rank ||
        !iron_array_get_element_type(lower_bound_array) || iron_array_get_element_type(lower_bound_array)->element_type != IRON_TYPE_I4)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array lower bounds must match the lengths array");
    }

    managed_lengths = (const iron_i32 *)iron_array_get_const_data(length_array);
    managed_lower_bounds = lower_bound_array ? (const iron_i32 *)iron_array_get_const_data(lower_bound_array) : NULL;
    for (dimension = 0; dimension < rank; dimension++) {
        if (managed_lengths[dimension] < 0) {
            return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "Array lengths must be non-negative");
        }

        lengths[dimension] = (iron_u32)managed_lengths[dimension];
        lower_bounds[dimension] = managed_lower_bounds ? managed_lower_bounds[dimension] : 0;
        if ((lengths[dimension] == 0 && lower_bounds[dimension] == INT_MIN) ||
            (lengths[dimension] > 0 && (iron_i64)lower_bounds[dimension] + (iron_i64)lengths[dimension] - 1 > INT_MAX)) {
            return IRON_ERROR(IRON_ERR_ARITHMETIC_OVERFLOW, "Array bounds exceed the Int32 index range");
        }
    }

    /* Void, byref and open element types are refused after the bounds, as .NET's InternalCreate does; the managed caller
     * throws NotSupportedException with the message for the element type. */
    if (iron_corlib_type_is_void(element_type) || element_type->kind == IRON_KIND_BYREF || iron_type_contains_generic_parameters(element_type)) {
        result->type = IRON_VAL_OBJ;
        result->value.obj = NULL;
        return IRON_SUCCESS;
    }

    array_type = rank == 1 && !lower_bound_array ? iron_type_make_array(ctx->domain, element_type, 1) : iron_type_make_mdarray(ctx->domain, element_type, rank);
    if (!array_type) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to create the array runtime type");
    }

    array = iron_gc_alloc_mdarray(ctx, array_type, lengths, lower_bounds, rank);
    if (!array) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the array");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = array;
    return IRON_SUCCESS;
}
