/*
 * IronNet CLR Interpreter
 * corlib/int32.c - decimal digits of integers for System.Number
 *
 * The default ToString of every integer type ends here: the digit loop runs natively, the managed Number class
 * handles format strings and cultures whose negative sign is not "-".
 */

#include "iron/corlib.h"
#include <string.h>

static iron_result_t decimal_string(iron_exec_context_t *ctx, iron_u64 magnitude, iron_bool negative, iron_stack_value_t *result)
{
    char buffer[24];
    char *cursor;
    void *string;

    if (!ctx || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number decimal formatting requires a context and a result slot");
    }

    cursor = buffer + sizeof(buffer);
    *--cursor = '\0';
    do {
        *--cursor = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude != 0);
    if (negative) {
        *--cursor = '-';
    }

    string = iron_string_new_utf8(ctx, cursor);
    if (!string) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate string");
    }
    result->type = IRON_VAL_OBJ;
    result->value.obj = string;
    return IRON_SUCCESS;
}

/* Number.Int64ToDecStrInvariant(long value): the decimal digits, with '-' before a negative value. */
iron_result_t icall_Number_Int64ToDecStrInvariant(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_i64 value;

    if (!args || arg_count < 1) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.Int64ToDecStrInvariant requires a value");
    }
    value = args[0].value.i64;
    return decimal_string(ctx, value < 0 ? (iron_u64)0 - (iron_u64)value : (iron_u64)value, value < 0, result);
}

/* Number.UInt64ToDecStr(ulong value) */
iron_result_t icall_Number_UInt64ToDecStr(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    if (!args || arg_count < 1) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.UInt64ToDecStr requires a value");
    }
    return decimal_string(ctx, (iron_u64)args[0].value.i64, IRON_FALSE, result);
}
