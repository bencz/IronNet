/*
 * IronNet CLR Interpreter
 * corlib/string.c - System.String internal calls and helpers
 */

#include "iron/corlib.h"
#include "iron/exec.h"
#include "iron/gc.h"
#include "iron/platform.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ============================================================================
 * String Helpers
 * ============================================================================ */

iron_u32 iron_string_get_length(void *str_obj)
{
    if (!str_obj) return 0;
    return *((iron_u32 *)str_obj);
}

iron_u16 *iron_string_get_chars(void *str_obj)
{
    if (!str_obj) return NULL;
    return (iron_u16 *)((iron_u8 *)str_obj + sizeof(iron_u32));
}

void *iron_gc_alloc_string_utf8(iron_exec_context_t *ctx, const char *utf8)
{
    const iron_u8 *input;
    iron_size byte_length;
    iron_size input_index;
    iron_u32 utf16_length;
    void *str_obj;
    iron_u16 *chars;
    
    if (!ctx || !utf8) return NULL;

    byte_length = strlen(utf8);
    if (byte_length > UINT32_MAX) {
        return NULL;
    }

    chars = (iron_u16 *)iron_alloc(ctx->allocator, byte_length * sizeof(iron_u16));
    if (!chars && byte_length != 0) return NULL;

    input = (const iron_u8 *)utf8;
    input_index = 0;
    utf16_length = 0;
    while (input_index < byte_length) {
        iron_u32 code_point;
        iron_size sequence_length;
        iron_u8 first;

        first = input[input_index];
        code_point = 0xFFFD;
        sequence_length = 1;
        if (first < 0x80) {
            code_point = first;
        } else if (first >= 0xC2 && first <= 0xDF && input_index + 1 < byte_length && (input[input_index + 1] & 0xC0) == 0x80) {
            code_point = ((iron_u32)(first & 0x1F) << 6) | (iron_u32)(input[input_index + 1] & 0x3F);
            sequence_length = 2;
        } else if (first >= 0xE0 && first <= 0xEF && input_index + 2 < byte_length && (input[input_index + 1] & 0xC0) == 0x80 &&
                   (input[input_index + 2] & 0xC0) == 0x80 && !(first == 0xE0 && input[input_index + 1] < 0xA0) &&
                   !(first == 0xED && input[input_index + 1] >= 0xA0)) {
            code_point = ((iron_u32)(first & 0x0F) << 12) | ((iron_u32)(input[input_index + 1] & 0x3F) << 6) | (iron_u32)(input[input_index + 2] & 0x3F);
            sequence_length = 3;
        } else if (first >= 0xF0 && first <= 0xF4 && input_index + 3 < byte_length && (input[input_index + 1] & 0xC0) == 0x80 &&
                   (input[input_index + 2] & 0xC0) == 0x80 && (input[input_index + 3] & 0xC0) == 0x80 &&
                   !(first == 0xF0 && input[input_index + 1] < 0x90) && !(first == 0xF4 && input[input_index + 1] >= 0x90)) {
            code_point = ((iron_u32)(first & 0x07) << 18) | ((iron_u32)(input[input_index + 1] & 0x3F) << 12) |
                         ((iron_u32)(input[input_index + 2] & 0x3F) << 6) | (iron_u32)(input[input_index + 3] & 0x3F);
            sequence_length = 4;
        }

        input_index += sequence_length;
        if (code_point <= 0xFFFF) {
            chars[utf16_length++] = (iron_u16)code_point;
        } else {
            code_point -= 0x10000;
            chars[utf16_length++] = (iron_u16)(0xD800 + (code_point >> 10));
            chars[utf16_length++] = (iron_u16)(0xDC00 + (code_point & 0x3FF));
        }
    }

    str_obj = iron_gc_alloc_string(ctx, chars, utf16_length);
    if (chars) {
        iron_free(ctx->allocator, chars, byte_length * sizeof(iron_u16));
    }

    return str_obj;
}

void *iron_string_new_utf8(iron_exec_context_t *ctx, const char *utf8)
{
    return iron_gc_alloc_string_utf8(ctx, utf8);
}

void *iron_string_new_utf16(iron_exec_context_t *ctx, 
                            const iron_u16 *src_chars, iron_u32 length)
{
    if (!ctx) return NULL;

    return iron_gc_alloc_string(ctx, src_chars, length);
}

static iron_u32 utf16_next_code_point(const iron_u16 *characters, iron_u32 length, iron_u32 *index)
{
    iron_u32 code_point;

    code_point = characters[*index];
    if (code_point >= 0xD800 && code_point <= 0xDBFF && *index + 1 < length && characters[*index + 1] >= 0xDC00 && characters[*index + 1] <= 0xDFFF) {
        code_point = 0x10000 + ((code_point - 0xD800) << 10) + ((iron_u32)characters[*index + 1] - 0xDC00);
        (*index)++;
    } else if (code_point >= 0xD800 && code_point <= 0xDFFF) {
        code_point = 0xFFFD;
    }

    return code_point;
}

static iron_size utf8_code_point_size(iron_u32 code_point)
{
    if (code_point < 0x80) {
        return 1;
    }
    if (code_point < 0x800) {
        return 2;
    }
    if (code_point < 0x10000) {
        return 3;
    }

    return 4;
}

char *iron_string_to_utf8(iron_exec_context_t *ctx, void *str_obj)
{
    iron_u32 len, i;
    iron_u16 *chars;
    char *result;
    iron_size byte_length;
    iron_size output_index;
    
    if (!ctx || !str_obj) return NULL;
    
    len = iron_string_get_length(str_obj);
    chars = iron_string_get_chars(str_obj);
    
    byte_length = 0;
    for (i = 0; i < len; i++) {
        iron_u32 code_point;
        iron_size encoded_size;

        code_point = utf16_next_code_point(chars, len, &i);
        encoded_size = utf8_code_point_size(code_point);
        if (byte_length > (iron_size)-1 - encoded_size) {
            return NULL;
        }
        byte_length += encoded_size;
    }

    if (byte_length == (iron_size)-1) {
        return NULL;
    }

    result = (char *)iron_alloc(ctx->allocator, byte_length + 1);
    if (!result) return NULL;

    output_index = 0;
    for (i = 0; i < len; i++) {
        iron_u32 code_point;

        code_point = utf16_next_code_point(chars, len, &i);

        if (code_point < 0x80) {
            result[output_index++] = (char)code_point;
        } else if (code_point < 0x800) {
            result[output_index++] = (char)(0xC0 | (code_point >> 6));
            result[output_index++] = (char)(0x80 | (code_point & 0x3F));
        } else if (code_point < 0x10000) {
            result[output_index++] = (char)(0xE0 | (code_point >> 12));
            result[output_index++] = (char)(0x80 | ((code_point >> 6) & 0x3F));
            result[output_index++] = (char)(0x80 | (code_point & 0x3F));
        } else {
            result[output_index++] = (char)(0xF0 | (code_point >> 18));
            result[output_index++] = (char)(0x80 | ((code_point >> 12) & 0x3F));
            result[output_index++] = (char)(0x80 | ((code_point >> 6) & 0x3F));
            result[output_index++] = (char)(0x80 | (code_point & 0x3F));
        }
    }
    result[output_index] = '\0';
    
    return result;
}

/* ============================================================================
 * System.String Internal Calls
 * ============================================================================ */

static iron_result_t string_constructor_result(void *string_object, iron_stack_value_t *result)
{
    if (!string_object) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate string");
    }
    if (!result) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "String constructor requires a result slot");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = string_object;
    return IRON_SUCCESS;
}

/* The string constructors are internal calls that the interpreter runs in place of newobj, so they validate their
 * arguments here, in the order and with the messages of .NET's String.Ctor helpers. The exceptions are created from
 * the message alone: their ParamName and ActualValue stay null. */
static iron_result_t throw_constructor_exception(iron_exec_context_t *ctx, iron_well_known_type_t exception_type, const char *message)
{
    iron_thread_context_t *thread;

    thread = iron_exec_get_current_thread(ctx);
    if (!thread || !iron_throw_new_type(thread, iron_domain_well_known_type(ctx->domain, exception_type), message)) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "String constructor argument is out of range");
    }
    return IRON_ERROR(IRON_ERR_EXCEPTION, "String constructor threw an exception");
}

/* ArgumentOutOfRangeException.ThrowIfNegative(value). */
static iron_result_t throw_negative_argument(iron_exec_context_t *ctx, const char *name, iron_i32 value)
{
    char message[160];

    snprintf(message, sizeof(message), "%s ('%ld') must be a non-negative value. (Parameter '%s')\nActual value was %ld.", name, (long)value, name, (long)value);
    return throw_constructor_exception(ctx, IRON_WELL_KNOWN_ARGUMENT_OUT_OF_RANGE_EXCEPTION, message);
}

/* new ArgumentOutOfRangeException(name, SR.ArgumentOutOfRange_PartialWCHAR). */
static iron_result_t throw_partial_wchar(iron_exec_context_t *ctx, const char *name)
{
    char message[128];

    snprintf(message, sizeof(message), "Pointer startIndex and length do not refer to a valid string. (Parameter '%s')", name);
    return throw_constructor_exception(ctx, IRON_WELL_KNOWN_ARGUMENT_OUT_OF_RANGE_EXCEPTION, message);
}

iron_result_t icall_String_ctor_CharCount(iron_exec_context_t *ctx,
                                          iron_stack_value_t *args,
                                          iron_u32 arg_count,
                                          iron_stack_value_t *result)
{
    void *string_object;
    iron_u16 *characters;
    iron_i32 count;
    iron_u32 index;

    if (!ctx || !args || arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String(char, int) requires a character and count");
    }

    count = args[2].value.i32;
    if (count < 0) {
        return throw_negative_argument(ctx, "count", count);
    }

    string_object = iron_gc_alloc_string(ctx, NULL, (iron_u32)count);
    if (!string_object) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate string");
    }

    characters = iron_string_get_chars(string_object);
    for (index = 0; index < (iron_u32)count; index++) {
        characters[index] = (iron_u16)args[1].value.i32;
    }

    return string_constructor_result(string_object, result);
}

iron_result_t icall_String_ctor_CharArray(iron_exec_context_t *ctx,
                                          iron_stack_value_t *args,
                                          iron_u32 arg_count,
                                          iron_stack_value_t *result)
{
    void *array;
    iron_u32 length;

    if (!ctx || !args || arg_count < 2) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String(char[]) requires a character array");
    }

    array = iron_corlib_object_argument(&args[1]);
    if (!array) {
        return string_constructor_result(iron_gc_alloc_string(ctx, NULL, 0), result);
    }
    if (iron_array_get_element_size(array) != sizeof(iron_u16)) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "String constructor requires a character array");
    }

    length = iron_array_get_length(array);
    return string_constructor_result(iron_gc_alloc_string(ctx, (const iron_u16 *)iron_array_get_const_data(array), length), result);
}

iron_result_t icall_String_ctor_CharArrayRange(iron_exec_context_t *ctx,
                                               iron_stack_value_t *args,
                                               iron_u32 arg_count,
                                               iron_stack_value_t *result)
{
    void *array;
    const iron_u16 *characters;
    iron_u32 array_length;
    iron_i32 start_index;
    iron_i32 length;
    char message[160];

    if (!ctx || !args || arg_count < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String(char[], int, int) requires an array, start index, and length");
    }

    array = iron_corlib_object_argument(&args[1]);
    if (!array) {
        return throw_constructor_exception(ctx, IRON_WELL_KNOWN_ARGUMENT_NULL_EXCEPTION, "Value cannot be null. (Parameter 'value')");
    }
    if (iron_array_get_element_size(array) != sizeof(iron_u16)) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "String constructor requires a character array");
    }

    array_length = iron_array_get_length(array);
    start_index = args[2].value.i32;
    length = args[3].value.i32;
    if (start_index < 0) {
        return throw_negative_argument(ctx, "startIndex", start_index);
    }
    if (length < 0) {
        return throw_negative_argument(ctx, "length", length);
    }
    if ((iron_i64)start_index > (iron_i64)array_length - length) {
        snprintf(message, sizeof(message), "startIndex ('%ld') must be less than or equal to '%lld'. (Parameter 'startIndex')\nActual value was %ld.",
                 (long)start_index, (long long)((iron_i64)array_length - length), (long)start_index);
        return throw_constructor_exception(ctx, IRON_WELL_KNOWN_ARGUMENT_OUT_OF_RANGE_EXCEPTION, message);
    }

    characters = (const iron_u16 *)iron_array_get_const_data(array);
    return string_constructor_result(iron_gc_alloc_string(ctx, characters + start_index, (iron_u32)length), result);
}

iron_result_t icall_String_ctor_CharPointer(iron_exec_context_t *ctx,
                                            iron_stack_value_t *args,
                                            iron_u32 arg_count,
                                            iron_stack_value_t *result)
{
    const iron_u16 *characters;
    iron_size length;

    if (!ctx || !args || arg_count < 2) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String(char*) requires a character pointer");
    }

    characters = (const iron_u16 *)iron_corlib_pointer_argument(&args[1]);
    if (!characters) {
        return string_constructor_result(iron_gc_alloc_string(ctx, NULL, 0), result);
    }

    length = 0;
    while (characters[length] != 0) {
        if (length == UINT32_MAX) {
            return IRON_ERROR(IRON_ERR_ARITHMETIC_OVERFLOW, "String character pointer is too long");
        }
        length++;
    }

    return string_constructor_result(iron_gc_alloc_string(ctx, characters, (iron_u32)length), result);
}

iron_result_t icall_String_ctor_CharPointerRange(iron_exec_context_t *ctx,
                                                 iron_stack_value_t *args,
                                                 iron_u32 arg_count,
                                                 iron_stack_value_t *result)
{
    const iron_u16 *characters;
    iron_i32 start_index;
    iron_i32 length;

    if (!ctx || !args || arg_count < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String(char*, int, int) requires a pointer, start index, and length");
    }

    characters = (const iron_u16 *)iron_corlib_pointer_argument(&args[1]);
    start_index = args[2].value.i32;
    length = args[3].value.i32;
    if (length < 0) {
        return throw_negative_argument(ctx, "length", length);
    }
    if (start_index < 0) {
        return throw_negative_argument(ctx, "startIndex", start_index);
    }
    if ((uintptr_t)start_index > (UINTPTR_MAX - (uintptr_t)characters) / sizeof(iron_u16)) {
        return throw_partial_wchar(ctx, "startIndex");
    }
    if (length == 0) {
        return string_constructor_result(iron_gc_alloc_string(ctx, NULL, 0), result);
    }
    if (!characters) {
        return throw_partial_wchar(ctx, "ptr");
    }

    return string_constructor_result(iron_gc_alloc_string(ctx, characters + start_index, (iron_u32)length), result);
}

iron_result_t icall_String_get_Length(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *str_obj;
    
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String.Length requires 'this'");
    }
    
    str_obj = (args[0].type == IRON_VAL_PTR) ? args[0].value.ptr : args[0].value.obj;
    
    result->type = IRON_VAL_I32;
    result->value.i32 = str_obj ? (iron_i32)iron_string_get_length(str_obj) : 0;
    
    return IRON_SUCCESS;
}

iron_result_t icall_String_get_Chars(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *str_obj;
    iron_i32 index;
    iron_u32 len;
    iron_u16 *chars;
    
    (void)ctx;
    
    if (arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String.Chars requires 'this' and index");
    }
    
    str_obj = (args[0].type == IRON_VAL_PTR) ? args[0].value.ptr : args[0].value.obj;
    index = args[1].value.i32;
    
    if (!str_obj) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }
    
    len = iron_string_get_length(str_obj);
    if (index < 0 || (iron_u32)index >= len) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Index was outside the bounds of the array.");
    }
    
    chars = iron_string_get_chars(str_obj);
    result->type = IRON_VAL_I32;
    result->value.i32 = chars[index];
    
    return IRON_SUCCESS;
}

iron_result_t icall_String_Equals(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    void *str1, *str2;
    iron_u32 len1, len2, i;
    iron_u16 *chars1, *chars2;

    (void)ctx;

    if (arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String.Equals requires two strings");
    }

    str1 = (args[0].type == IRON_VAL_PTR) ? args[0].value.ptr : args[0].value.obj;
    str2 = (args[1].type == IRON_VAL_PTR) ? args[1].value.ptr : args[1].value.obj;

    if (str1 == str2) {
        result->type = IRON_VAL_I32;
        result->value.i32 = 1;
        return IRON_SUCCESS;
    }

    if (!str1 || !str2) {
        result->type = IRON_VAL_I32;
        result->value.i32 = 0;
        return IRON_SUCCESS;
    }

    len1 = iron_string_get_length(str1);
    len2 = iron_string_get_length(str2);

    if (len1 != len2) {
        result->type = IRON_VAL_I32;
        result->value.i32 = 0;
        return IRON_SUCCESS;
    }

    chars1 = iron_string_get_chars(str1);
    chars2 = iron_string_get_chars(str2);

    for (i = 0; i < len1; i++) {
        if (chars1[i] != chars2[i]) {
            result->type = IRON_VAL_I32;
            result->value.i32 = 0;
            return IRON_SUCCESS;
        }
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = 1;
    return IRON_SUCCESS;
}

/* String.InternCore(string): the context-wide intern table of ldstr (ECMA-335 III.4.16); the argument is never null. */
iron_result_t icall_String_InternCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *string;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String.InternCore requires a string");
    }

    string = iron_corlib_object_argument(&args[0]);
    result->type = IRON_VAL_OBJ;
    result->value.obj = string ? iron_exec_intern_string(ctx, string) : NULL;
    return IRON_SUCCESS;
}

/* String.IsInternedCore(string): the interned instance, or null. */
iron_result_t icall_String_IsInternedCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *string;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String.IsInternedCore requires a string");
    }

    string = iron_corlib_object_argument(&args[0]);
    result->type = IRON_VAL_OBJ;
    result->value.obj = string ? iron_exec_find_interned_string(ctx, string) : NULL;
    return IRON_SUCCESS;
}

iron_result_t icall_String_FastAllocateString(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_i32 length;
    void *str_obj;

    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "FastAllocateString requires length");
    }

    length = args[0].value.i32;
    if (length < 0) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "String length cannot be negative");
    }

    /* Allocate a string with the given length, chars zeroed */
    str_obj = iron_gc_alloc_string(ctx, NULL, (iron_u32)length);
    if (!str_obj) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate string");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = str_obj;

    return IRON_SUCCESS;
}

/* ============================================================================
 * System.SpanHelpers: loops over raw UTF-16 and byte memory
 *
 * The managed callers validate every pointer and length; these only run the loop. Characters are host-order UTF-16
 * code units, as in strings and char arrays.
 * ============================================================================ */

static iron_result_t span_int_result(iron_stack_value_t *result, iron_i32 value)
{
    if (!result) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "SpanHelpers call requires a result slot");
    }
    result->type = IRON_VAL_I32;
    result->value.i32 = value;
    return IRON_SUCCESS;
}

static iron_bool span_length_argument(const iron_stack_value_t *argument, iron_u32 *length)
{
    if (argument->value.i32 < 0) {
        return IRON_FALSE;
    }
    *length = (iron_u32)argument->value.i32;
    return IRON_TRUE;
}

/* Memmove(byte* destination, byte* source, long byteCount) */
iron_result_t icall_SpanHelpers_Memmove(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *destination;
    const void *source;
    iron_i64 byte_count;

    (void)ctx;
    (void)result;
    if (!args || arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Memmove requires a destination, a source and a length");
    }
    destination = iron_corlib_pointer_argument(&args[0]);
    source = iron_corlib_pointer_argument(&args[1]);
    byte_count = args[2].value.i64;
    if (byte_count < 0 || (iron_u64)byte_count > (iron_u64)SIZE_MAX) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "Memmove length is out of range");
    }
    if (byte_count != 0) {
        if (!destination || !source) {
            return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "Memmove received a null pointer");
        }
        memmove(destination, source, (size_t)byte_count);
    }
    return IRON_SUCCESS;
}

/* Fill(char* destination, char value, int count) */
iron_result_t icall_SpanHelpers_Fill(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_u16 *destination;
    iron_u16 value;
    iron_u32 count;
    iron_u32 index;

    (void)ctx;
    (void)result;
    if (!args || arg_count < 3 || !span_length_argument(&args[2], &count)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Fill requires a destination, a value and a count");
    }
    destination = (iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    value = (iron_u16)args[1].value.i32;
    if (count != 0 && !destination) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "Fill received a null pointer");
    }
    for (index = 0; index < count; index++) {
        destination[index] = value;
    }
    return IRON_SUCCESS;
}

/* IndexOfChar(char* searchSpace, char value, int length) and LastIndexOfChar with the same parameters */
static iron_result_t span_index_of_char(iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result, iron_bool last)
{
    const iron_u16 *search_space;
    iron_u16 value;
    iron_u32 length;
    iron_u32 index;

    if (!args || arg_count < 3 || !span_length_argument(&args[2], &length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "IndexOfChar requires a search space, a value and a length");
    }
    search_space = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    value = (iron_u16)args[1].value.i32;
    if (length != 0 && !search_space) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "IndexOfChar received a null pointer");
    }
    if (last) {
        for (index = length; index > 0; index--) {
            if (search_space[index - 1] == value) {
                return span_int_result(result, (iron_i32)(index - 1));
            }
        }
    } else {
        for (index = 0; index < length; index++) {
            if (search_space[index] == value) {
                return span_int_result(result, (iron_i32)index);
            }
        }
    }
    return span_int_result(result, -1);
}

iron_result_t icall_SpanHelpers_IndexOfChar(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_char(args, arg_count, result, IRON_FALSE);
}

iron_result_t icall_SpanHelpers_LastIndexOfChar(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_char(args, arg_count, result, IRON_TRUE);
}

/* Reads (char* first, int firstLength, char* second, int secondLength), the shape of every two-sequence helper. */
static iron_bool span_two_sequences(iron_stack_value_t *args, iron_u32 arg_count, const iron_u16 **first, iron_u32 *first_length,
                                    const iron_u16 **second, iron_u32 *second_length)
{
    if (!args || arg_count < 4 || !span_length_argument(&args[1], first_length) || !span_length_argument(&args[3], second_length)) {
        return IRON_FALSE;
    }
    *first = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    *second = (const iron_u16 *)iron_corlib_pointer_argument(&args[2]);
    return (*first_length == 0 || *first) && (*second_length == 0 || *second);
}

static iron_bool span_contains_char(const iron_u16 *values, iron_u32 value_count, iron_u16 value)
{
    iron_u32 index;

    for (index = 0; index < value_count; index++) {
        if (values[index] == value) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* IndexOfAnyChar(char* searchSpace, int length, char* values, int valuesLength) and LastIndexOfAnyChar */
static iron_result_t span_index_of_any_char(iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result, iron_bool last)
{
    const iron_u16 *search_space;
    const iron_u16 *values;
    iron_u32 length;
    iron_u32 value_count;
    iron_u32 index;

    if (!span_two_sequences(args, arg_count, &search_space, &length, &values, &value_count)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "IndexOfAnyChar requires a search space and a set of values");
    }
    if (last) {
        for (index = length; index > 0; index--) {
            if (span_contains_char(values, value_count, search_space[index - 1])) {
                return span_int_result(result, (iron_i32)(index - 1));
            }
        }
    } else {
        for (index = 0; index < length; index++) {
            if (span_contains_char(values, value_count, search_space[index])) {
                return span_int_result(result, (iron_i32)index);
            }
        }
    }
    return span_int_result(result, -1);
}

iron_result_t icall_SpanHelpers_IndexOfAnyChar(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_any_char(args, arg_count, result, IRON_FALSE);
}

iron_result_t icall_SpanHelpers_LastIndexOfAnyChar(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_any_char(args, arg_count, result, IRON_TRUE);
}

/* IndexOfSequence(char* searchSpace, int length, char* value, int valueLength) and LastIndexOfSequence: ordinal search;
 * an empty value matches at 0 and at length respectively. */
static iron_result_t span_index_of_sequence(iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result, iron_bool last)
{
    const iron_u16 *search_space;
    const iron_u16 *value;
    iron_u32 length;
    iron_u32 value_length;
    iron_u32 start;
    iron_u32 candidates;

    if (!span_two_sequences(args, arg_count, &search_space, &length, &value, &value_length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "IndexOfSequence requires a search space and a value");
    }
    if (value_length > length) {
        return span_int_result(result, -1);
    }
    candidates = length - value_length + 1;
    for (start = 0; start < candidates; start++) {
        iron_u32 position = last ? candidates - 1 - start : start;

        if (value_length == 0 || memcmp(search_space + position, value, (size_t)value_length * sizeof(iron_u16)) == 0) {
            return span_int_result(result, (iron_i32)position);
        }
    }
    return span_int_result(result, -1);
}

iron_result_t icall_SpanHelpers_IndexOfSequence(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_sequence(args, arg_count, result, IRON_FALSE);
}

iron_result_t icall_SpanHelpers_LastIndexOfSequence(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return span_index_of_sequence(args, arg_count, result, IRON_TRUE);
}

/* SequenceCompareTo(char* first, int firstLength, char* second, int secondLength): the difference of the first
 * differing code units, else the difference of the lengths (the ordinal comparison of .NET's SpanHelpers). */
iron_result_t icall_SpanHelpers_SequenceCompareTo(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *first;
    const iron_u16 *second;
    iron_u32 first_length;
    iron_u32 second_length;
    iron_u32 common;
    iron_u32 index;

    (void)ctx;
    if (!span_two_sequences(args, arg_count, &first, &first_length, &second, &second_length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "SequenceCompareTo requires two sequences");
    }
    common = first_length < second_length ? first_length : second_length;
    for (index = 0; index < common; index++) {
        if (first[index] != second[index]) {
            return span_int_result(result, (iron_i32)first[index] - (iron_i32)second[index]);
        }
    }
    return span_int_result(result, (iron_i32)first_length - (iron_i32)second_length);
}

/* The ASCII fast paths of the invariant ignore-case operations (corlib/System/Globalization/Ordinal.cs). In the simple
 * case mapping, an ASCII letter maps only to the other ASCII letter of the same name, and no other ASCII code unit
 * changes, so these stop at the first code unit outside ASCII and leave the rest to the managed Unicode path. */
#define SPAN_ASCII_LIMIT 0x80u

static iron_u16 span_ascii_to_upper(iron_u16 value)
{
    return value >= 'a' && value <= 'z' ? (iron_u16)(value - ('a' - 'A')) : value;
}

static iron_u16 span_ascii_to_lower(iron_u16 value)
{
    return value >= 'A' && value <= 'Z' ? (iron_u16)(value + ('a' - 'A')) : value;
}

/* EqualsIgnoreCaseAsciiPrefix(char* first, char* second, int length): the number of leading positions where both
 * code units are ASCII and equal ignoring case. */
iron_result_t icall_SpanHelpers_EqualsIgnoreCaseAsciiPrefix(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *first;
    const iron_u16 *second;
    iron_u32 length;
    iron_u32 index;

    (void)ctx;
    if (!args || arg_count < 3 || !span_length_argument(&args[2], &length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "EqualsIgnoreCaseAsciiPrefix requires two sequences and a length");
    }
    first = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    second = (const iron_u16 *)iron_corlib_pointer_argument(&args[1]);
    if (length != 0 && (!first || !second)) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "EqualsIgnoreCaseAsciiPrefix received a null pointer");
    }
    for (index = 0; index < length; index++) {
        if (first[index] >= SPAN_ASCII_LIMIT || second[index] >= SPAN_ASCII_LIMIT ||
            span_ascii_to_upper(first[index]) != span_ascii_to_upper(second[index])) {
            break;
        }
    }
    return span_int_result(result, (iron_i32)index);
}

/* IndexOfAsciiCaseChange(char* source, int length, bool toUpper): the index of the first code unit that is not ASCII or
 * that the mapping changes, length when there is none. */
iron_result_t icall_SpanHelpers_IndexOfAsciiCaseChange(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *source;
    iron_u32 length;
    iron_u32 index;
    iron_bool to_upper;

    (void)ctx;
    if (!args || arg_count < 3 || !span_length_argument(&args[1], &length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "IndexOfAsciiCaseChange requires a sequence, a length and a direction");
    }
    source = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    to_upper = args[2].value.i32 != 0;
    if (length != 0 && !source) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "IndexOfAsciiCaseChange received a null pointer");
    }
    for (index = 0; index < length; index++) {
        iron_u16 value = source[index];
        if (value >= SPAN_ASCII_LIMIT || (to_upper ? span_ascii_to_upper(value) : span_ascii_to_lower(value)) != value) {
            break;
        }
    }
    return span_int_result(result, (iron_i32)index);
}

/* ChangeCaseAscii(char* source, char* destination, int length, bool toUpper): writes the case mapping of the leading
 * ASCII code units of source to destination; the number written, which stops before the first code unit outside
 * ASCII. */
iron_result_t icall_SpanHelpers_ChangeCaseAscii(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *source;
    iron_u16 *destination;
    iron_u32 length;
    iron_u32 index;
    iron_bool to_upper;

    (void)ctx;
    if (!args || arg_count < 4 || !span_length_argument(&args[2], &length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ChangeCaseAscii requires a source, a destination, a length and a direction");
    }
    source = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    destination = (iron_u16 *)iron_corlib_pointer_argument(&args[1]);
    to_upper = args[3].value.i32 != 0;
    if (length != 0 && (!source || !destination)) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "ChangeCaseAscii received a null pointer");
    }
    for (index = 0; index < length && source[index] < SPAN_ASCII_LIMIT; index++) {
        destination[index] = to_upper ? span_ascii_to_upper(source[index]) : span_ascii_to_lower(source[index]);
    }
    return span_int_result(result, (iron_i32)index);
}

/* Licensed to the .NET Foundation under one or more agreements.
 * The .NET Foundation licenses this file to you under the MIT license.
 * Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Marvin.cs
 * (Marvin32, translated to C in icall_SpanHelpers_ComputeHash and its helpers). The input is the sequence of UTF-16 code units read as
 * little-endian 32-bit words, two units per word, so the result does not depend on the host's byte order. */
static iron_u32 marvin_rotate_left(iron_u32 value, int count)
{
    return (value << count) | (value >> (32 - count));
}

static void marvin_block(iron_u32 *rp0, iron_u32 *rp1)
{
    iron_u32 p0 = *rp0;
    iron_u32 p1 = *rp1;

    p1 ^= p0;
    p0 = marvin_rotate_left(p0, 20);
    p0 += p1;
    p1 = marvin_rotate_left(p1, 9);
    p1 ^= p0;
    p0 = marvin_rotate_left(p0, 27);
    p0 += p1;
    p1 = marvin_rotate_left(p1, 19);
    *rp0 = p0;
    *rp1 = p1;
}

/* SpanHelpers.ComputeHash(char* data, int length, ulong seed): Marvin32 of the code units with the per-process seed. */
iron_result_t icall_SpanHelpers_ComputeHash(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *data;
    iron_u32 length;
    iron_u64 seed;
    iron_u32 p0;
    iron_u32 p1;
    iron_u32 index;
    iron_u32 partial;

    (void)ctx;
    if (!args || arg_count < 3 || !span_length_argument(&args[1], &length)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ComputeHash requires data, a length and a seed");
    }
    data = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    if (length != 0 && !data) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "ComputeHash received a null pointer");
    }
    seed = (iron_u64)args[2].value.i64;
    p0 = (iron_u32)seed;
    p1 = (iron_u32)(seed >> 32);
    for (index = 0; index + 1 < length; index += 2) {
        p0 += (iron_u32)data[index] | ((iron_u32)data[index + 1] << 16);
        marvin_block(&p0, &p1);
    }
    /* The final word holds the remaining code unit, if any, followed by the 0x80 padding byte. */
    partial = (length & 1) != 0 ? ((iron_u32)data[length - 1] | 0x800000u) : 0x80u;
    p0 += partial;
    marvin_block(&p0, &p1);
    marvin_block(&p0, &p1);
    return span_int_result(result, (iron_i32)(p1 ^ p0));
}
