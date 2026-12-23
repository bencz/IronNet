/*
 * IronNet CLR Interpreter
 * corlib/environment.c - System.Environment internal calls
 */

#include "iron/corlib.h"
#include "iron/exec.h"
#include "iron/platform.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * System.Environment Internal Calls
 * ============================================================================ */

iron_result_t icall_Environment_get_TickCount(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    (void)args;
    (void)arg_count;
    
    if (!result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "TickCount requires result");
    }
    
    result->value.i32 = (iron_i32)iron_platform_monotonic_milliseconds();
    result->type = IRON_VAL_I32;
    
    return IRON_SUCCESS;
}

iron_result_t icall_Environment_GetUtcNowTicks(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    iron_i64 ticks;

    (void)ctx;
    (void)args;
    (void)arg_count;
    if (!result || !iron_platform_get_utc_ticks(&ticks)) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Cannot read the UTC system clock");
    }

    result->value.i64 = ticks;
    result->type = IRON_VAL_I64;
    return IRON_SUCCESS;
}

/* Interop.GetRandomBytes(byte* buffer, int length): cryptographically strong random bytes from the platform, the
 * source .NET uses for its string hash seed and for seeding Random. */
iron_result_t icall_Interop_GetRandomBytes(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *buffer;
    iron_i32 length;

    (void)ctx;
    (void)result;
    if (!args || arg_count < 2) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Interop.GetRandomBytes requires a buffer and a length");
    }

    buffer = iron_corlib_pointer_argument(&args[0]);
    length = args[1].value.i32;
    if (length < 0 || (length != 0 && !buffer)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Interop.GetRandomBytes received an invalid buffer");
    }
    if (length != 0 && !iron_platform_random_bytes(buffer, (iron_size)length)) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "No random bytes are available from the platform");
    }
    return IRON_SUCCESS;
}

/* BitConverter.IsLittleEndianCore(): the host's byte order as the runtime detects it. */
iron_result_t icall_BitConverter_IsLittleEndianCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    (void)args;
    (void)arg_count;
    if (!result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "BitConverter.IsLittleEndianCore requires a result slot");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = iron_detect_endian() == IRON_ENDIAN_LITTLE ? 1 : 0;
    return IRON_SUCCESS;
}

/* DateTime.GetLocalUtcOffsetCore(long unixSecondsUtc): the offset of the local time zone from UTC at that instant, in
 * seconds, shifted left by one with bit 0 set when daylight saving time is in effect; long.MinValue when the system
 * cannot convert the instant. */
iron_result_t icall_DateTime_GetLocalUtcOffsetCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_i32 offset_seconds;
    iron_bool is_dst;

    (void)ctx;
    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "DateTime.GetLocalUtcOffsetCore requires an instant and result slot");
    }

    result->type = IRON_VAL_I64;
    if (!iron_platform_local_utc_offset(args[0].value.i64, &offset_seconds, &is_dst)) {
        result->value.i64 = INT64_MIN;
        return IRON_SUCCESS;
    }
    result->value.i64 = (iron_i64)offset_seconds * 2 + (is_dst ? 1 : 0);
    return IRON_SUCCESS;
}

iron_result_t icall_Environment_Exit(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    int exit_code = 0;
    
    (void)ctx;
    (void)result;
    
    if (arg_count >= 1) {
        exit_code = args[0].value.i32;
    }
    
    exit(exit_code);
}

/* Environment.FailFastCore(string text): writes text and ends the process (iron_fail_fast flushes standard output
 * first and aborts, so no finally block or finalizer runs). */
iron_result_t icall_Environment_FailFastCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char *text;

    (void)result;
    text = (args && arg_count >= 1) ? iron_string_to_utf8(ctx, iron_corlib_object_argument(&args[0])) : NULL;
    iron_fail_fast(text ? text : "Process terminated.");
}

/* DebugProvider.WriteCore(string message): the platform's debug log, where .NET writes Debug output when no debugger
 * listens (syslog at LOG_DEBUG on Unix, OutputDebugString on Windows). The argument is never null. */
iron_result_t icall_DebugProvider_WriteCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char *text;
    iron_size length;

    (void)result;
    if (!ctx || !args || arg_count < 1) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "DebugProvider.WriteCore requires a message");
    }

    text = iron_string_to_utf8(ctx, iron_corlib_object_argument(&args[0]));
    if (!text) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to convert the debug message");
    }
    length = strlen(text);
    iron_platform_debug_log(text, length);
    iron_free(ctx->allocator, text, length + 1);
    return IRON_SUCCESS;
}

iron_result_t icall_Environment_get_CurrentDirectory(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char *buffer;
    iron_size size;
    iron_size length;

    (void)args;
    (void)arg_count;
    if (!ctx || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Environment.CurrentDirectory requires a result slot");
    }

    size = 256;
    for (;;) {
        buffer = (char *)iron_alloc(ctx->allocator, size);
        if (!buffer) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the current directory buffer");
        }
        length = iron_platform_get_current_directory(buffer, size);
        if (length == 0 || length < size) {
            break;
        }
        iron_free(ctx->allocator, buffer, size);
        if (!iron_size_mul_add(length > size ? length : size, 2, 0, &size)) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "The current directory path is too long");
        }
    }

    if (length == 0) {
        iron_free(ctx->allocator, buffer, size);
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "The current directory cannot be read");
    }
    result->type = IRON_VAL_OBJ;
    result->value.obj = iron_string_new_utf8(ctx, buffer);
    iron_free(ctx->allocator, buffer, size);
    return result->value.obj ? IRON_SUCCESS : IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the current directory string");
}

/* Stopwatch.GetTimestamp(): the monotonic clock in 100 ns ticks (Stopwatch.Frequency), from a 64-bit millisecond
 * count, so it does not wrap. */
iron_result_t icall_Stopwatch_GetTimestamp(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    (void)args;
    (void)arg_count;
    if (!result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Stopwatch.GetTimestamp requires a result slot");
    }

    result->type = IRON_VAL_I64;
    result->value.i64 = (iron_i64)(iron_platform_monotonic_milliseconds() * 10000u);
    return IRON_SUCCESS;
}
