/*
 * IronNet CLR Interpreter
 * corlib/console.c - the standard streams behind System.Console (System.ConsolePal)
 *
 * The managed Console owns the writers, readers and encodings; these calls only move bytes. Stream numbers follow the
 * C convention: 0 standard input, 1 standard output, 2 standard error. A blocking read suspends the execution lock so
 * that other managed threads keep running while it waits.
 */

#include "iron/corlib.h"
#include <stdio.h>
#include <string.h>

static FILE *console_stream(iron_i32 stream)
{
    switch (stream) {
        case 1:
            return stdout;
        case 2:
            return stderr;
        default:
            return NULL;
    }
}

/* ConsolePal.WriteString(int stream, string value): writes value as UTF-8; a lone surrogate becomes U+FFFD, as the
 * replacement fallback of .NET's console encoder makes it. */
iron_result_t icall_ConsolePal_WriteString(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    unsigned char buffer[1024];
    const iron_u16 *chars;
    void *string;
    FILE *output;
    iron_u32 length;
    iron_u32 index;
    size_t used;

    (void)ctx;
    (void)result;
    if (!args || arg_count < 2) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.WriteString requires a stream and a string");
    }
    output = console_stream(args[0].value.i32);
    string = iron_corlib_object_argument(&args[1]);
    if (!output) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.WriteString requires stream 1 or 2");
    }
    if (!string) {
        return IRON_SUCCESS;
    }

    length = iron_string_get_length(string);
    chars = iron_string_get_chars(string);
    used = 0;
    for (index = 0; index < length; index++) {
        iron_u32 code_point = chars[index];

        if (used + 4 > sizeof(buffer)) {
            fwrite(buffer, 1, used, output);
            used = 0;
        }
        if (code_point >= 0xD800 && code_point <= 0xDBFF && index + 1 < length && chars[index + 1] >= 0xDC00 && chars[index + 1] <= 0xDFFF) {
            code_point = 0x10000 + ((code_point - 0xD800) << 10) + (iron_u32)(chars[index + 1] - 0xDC00);
            index++;
        } else if (code_point >= 0xD800 && code_point <= 0xDFFF) {
            code_point = 0xFFFD;
        }

        if (code_point < 0x80) {
            buffer[used++] = (unsigned char)code_point;
        } else if (code_point < 0x800) {
            buffer[used++] = (unsigned char)(0xC0 | (code_point >> 6));
            buffer[used++] = (unsigned char)(0x80 | (code_point & 0x3F));
        } else if (code_point < 0x10000) {
            buffer[used++] = (unsigned char)(0xE0 | (code_point >> 12));
            buffer[used++] = (unsigned char)(0x80 | ((code_point >> 6) & 0x3F));
            buffer[used++] = (unsigned char)(0x80 | (code_point & 0x3F));
        } else {
            buffer[used++] = (unsigned char)(0xF0 | (code_point >> 18));
            buffer[used++] = (unsigned char)(0x80 | ((code_point >> 12) & 0x3F));
            buffer[used++] = (unsigned char)(0x80 | ((code_point >> 6) & 0x3F));
            buffer[used++] = (unsigned char)(0x80 | (code_point & 0x3F));
        }
    }
    if (used != 0) {
        fwrite(buffer, 1, used, output);
    }
    fflush(output);
    return IRON_SUCCESS;
}

/* ConsolePal.WriteBytes(int stream, byte[] buffer, int offset, int count): the managed caller validated the range. */
iron_result_t icall_ConsolePal_WriteBytes(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *array;
    FILE *output;
    iron_i32 offset;
    iron_i32 count;

    (void)ctx;
    (void)result;
    if (!args || arg_count < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.WriteBytes requires a stream, a buffer, an offset and a count");
    }
    output = console_stream(args[0].value.i32);
    array = iron_corlib_object_argument(&args[1]);
    offset = args[2].value.i32;
    count = args[3].value.i32;
    if (!output || !array || iron_array_get_element_size(array) != 1 || offset < 0 || count < 0 ||
        (iron_u32)offset > iron_array_get_length(array) || (iron_u32)count > iron_array_get_length(array) - (iron_u32)offset) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.WriteBytes received an invalid stream or range");
    }

    fwrite((const iron_u8 *)iron_array_get_const_data(array) + offset, 1, (size_t)count, output);
    fflush(output);
    return IRON_SUCCESS;
}

/* ConsolePal.ReadBytes(byte[] buffer, int count): reads from standard input up to count bytes, stopping after a
 * newline; returns the number read, 0 at the end of the input. */
iron_result_t icall_ConsolePal_ReadBytes(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_u8 *data;
    void *array;
    iron_i32 count;
    iron_i32 read;
    iron_bool suspended;

    if (!args || arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.ReadBytes requires a buffer and a count");
    }
    array = iron_corlib_object_argument(&args[0]);
    count = args[1].value.i32;
    if (!array || iron_array_get_element_size(array) != 1 || count < 0 || (iron_u32)count > iron_array_get_length(array)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "ConsolePal.ReadBytes received an invalid buffer or count");
    }

    data = (iron_u8 *)iron_array_get_data(array);
    read = 0;
    /* Other threads may run, and collect, while this one waits: the collector does not move objects and the array
     * stays rooted by the caller's evaluation stack, so the bytes can be stored into it meanwhile. */
    suspended = iron_exec_suspend_execution(ctx);
    while (read < count) {
        int c = getchar();

        if (c == EOF) {
            break;
        }
        data[read++] = (iron_u8)c;
        if (c == '\n') {
            break;
        }
    }
    iron_exec_resume_execution(ctx, suspended);

    result->type = IRON_VAL_I32;
    result->value.i32 = read;
    return IRON_SUCCESS;
}
