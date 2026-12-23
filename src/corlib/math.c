/*
 * IronNet CLR Interpreter
 * corlib/math.c - System.Math internal calls
 */

#include "iron/corlib.h"
#include <limits.h>
#include <math.h>

/* ============================================================================
 * System.Math Internal Calls
 * ============================================================================ */

iron_result_t icall_Math_Abs_Double(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Abs requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = fabs(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Sin(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Sin requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = sin(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Cos(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Cos requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = cos(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Tan(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Tan requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = tan(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Sqrt(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Sqrt requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = sqrt(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Pow(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Pow requires x and y");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = pow(args[0].value.f64, args[1].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Log(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Log requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = log(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Log10(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Log10 requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = log10(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Exp(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Exp requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = exp(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Floor(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Floor requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = floor(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Ceiling(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Ceiling requires value");
    }
    
    result->type = IRON_VAL_F64;
    result->value.f64 = ceil(args[0].value.f64);
    
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Round(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result)
{
    double value;
    double integral;
    double fraction;

    (void)ctx;
    
    if (arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Math.Round requires value");
    }
    
    value = args[0].value.f64;
    if (!isfinite(value) || value == 0.0) {
        result->type = IRON_VAL_F64;
        result->value.f64 = value;
        return IRON_SUCCESS;
    }

    integral = floor(value);
    fraction = value - integral;

    if (fraction > 0.5 || (fraction == 0.5 && fmod(fabs(integral), 2.0) != 0.0)) {
        integral += 1.0;
    }

    if (integral == 0.0) {
        integral = copysign(0.0, value);
    }

    result->type = IRON_VAL_F64;
    result->value.f64 = integral;
    
    return IRON_SUCCESS;
}


/* The remaining libm functions of System.Math: each takes and returns doubles, the C library computes them. */
static iron_result_t double_function_result(iron_stack_value_t *args, iron_u32 arg_count, iron_u32 required, iron_stack_value_t *result,
                                            double value)
{
    (void)args;
    if (arg_count < required || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "System.Math function requires its arguments and a result slot");
    }
    result->type = IRON_VAL_F64;
    result->value.f64 = value;
    return IRON_SUCCESS;
}

iron_result_t icall_Math_Asin(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? asin(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Acos(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? acos(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Atan(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? atan(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Atan2(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 2, result, arg_count >= 2 ? atan2(args[0].value.f64, args[1].value.f64) : 0.0);
}

iron_result_t icall_Math_Sinh(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? sinh(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Cosh(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? cosh(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Tanh(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? tanh(args[0].value.f64) : 0.0);
}

iron_result_t icall_Math_Truncate(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    return double_function_result(args, arg_count, 1, result, arg_count >= 1 ? trunc(args[0].value.f64) : 0.0);
}
