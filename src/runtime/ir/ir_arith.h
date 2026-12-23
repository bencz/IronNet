/*
 * IronNet CLR Interpreter
 * ir_arith.h - The arithmetic, comparison and conversion rules of Partition III, written once for the IronIR handlers
 *
 * Every rule is a static inline function of the C types of its operands, used by the loop's handlers (ir_opcodes.def)
 * and by the translator's constant folding, so both compute the same result. The functions have no undefined or
 * implementation-defined behavior in C11: wrapping arithmetic is done on unsigned types and reinterpreted as the
 * signed exact-width type of the same width, which C11 (7.20.1.1) defines as two's complement without padding, so the
 * copy is exact and compiles to nothing; shift counts are masked as .NET masks them (the C# definition of << and >>,
 * which the .NET JIT applies to IL shifts too); float-to-integer conversions compare before they convert
 * (docs/design/ironir.md, section 6.5).
 */

#ifndef IRON_IR_ARITH_H
#define IRON_IR_ARITH_H

#include <stdint.h>
#include <string.h>
#include <math.h>

/* Results of the checked operations: OK, or the exception the instruction throws (III.3.31, III.3.55, III.1.2). */
enum {
    IR_ARITH_OK = 0,
    IR_ARITH_DIVIDE_BY_ZERO,
    IR_ARITH_OVERFLOW
};

static inline int32_t ir_i4_from_u4(uint32_t value)
{
    int32_t result;

    memcpy(&result, &value, sizeof(result));
    return result;
}

static inline int64_t ir_i8_from_u8(uint64_t value)
{
    int64_t result;

    memcpy(&result, &value, sizeof(result));
    return result;
}

/* The int32 value of the low 8 or 16 bits of value, sign-extended. */
static inline int32_t ir_sx8(uint32_t value)
{
    uint8_t low = (uint8_t)(value & 0xFFu);
    int8_t result;

    memcpy(&result, &low, sizeof(result));
    return result;
}

static inline int32_t ir_sx16(uint32_t value)
{
    uint16_t low = (uint16_t)(value & 0xFFFFu);
    int16_t result;

    memcpy(&result, &low, sizeof(result));
    return result;
}

/* A 16-bit instruction field read as a signed immediate or displacement. */
static inline int32_t ir_s16(uint16_t value)
{
    return ir_sx16(value);
}

/* Wrapping arithmetic (III.3.1, III.3.73, III.3.42), bitwise operations and shifts. */
static inline int32_t ir_add_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x + (uint32_t)y); }
static inline int32_t ir_sub_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x - (uint32_t)y); }
static inline int32_t ir_mul_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x * (uint32_t)y); }
static inline int32_t ir_and_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x & (uint32_t)y); }
static inline int32_t ir_or_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x | (uint32_t)y); }
static inline int32_t ir_xor_i4(int32_t x, int32_t y) { return ir_i4_from_u4((uint32_t)x ^ (uint32_t)y); }
static inline int32_t ir_neg_i4(int32_t x) { return ir_i4_from_u4(0u - (uint32_t)x); }
static inline int32_t ir_not_i4(int32_t x) { return ir_i4_from_u4(~(uint32_t)x); }
static inline int32_t ir_shl_i4(int32_t x, int32_t n) { return ir_i4_from_u4((uint32_t)x << ((uint32_t)n & 31u)); }
static inline int32_t ir_shr_un_i4(int32_t x, int32_t n) { return ir_i4_from_u4((uint32_t)x >> ((uint32_t)n & 31u)); }
/* The vacated high bits take the sign (III.3.59); a negative value is complemented around a shift of a non-negative
 * one, since C leaves the right shift of a negative value to the implementation. Compilers emit one arithmetic shift. */
static inline int32_t ir_shr_i4(int32_t x, int32_t n)
{
    uint32_t count = (uint32_t)n & 31u;

    return x < 0 ? ~(~x >> count) : x >> count;
}

static inline int64_t ir_add_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x + (uint64_t)y); }
static inline int64_t ir_sub_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x - (uint64_t)y); }
static inline int64_t ir_mul_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x * (uint64_t)y); }
static inline int64_t ir_and_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x & (uint64_t)y); }
static inline int64_t ir_or_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x | (uint64_t)y); }
static inline int64_t ir_xor_i8(int64_t x, int64_t y) { return ir_i8_from_u8((uint64_t)x ^ (uint64_t)y); }
static inline int64_t ir_neg_i8(int64_t x) { return ir_i8_from_u8(0u - (uint64_t)x); }
static inline int64_t ir_not_i8(int64_t x) { return ir_i8_from_u8(~(uint64_t)x); }
static inline int64_t ir_shl_i8(int64_t x, int32_t n) { return ir_i8_from_u8((uint64_t)x << ((uint32_t)n & 63u)); }
static inline int64_t ir_shr_un_i8(int64_t x, int32_t n) { return ir_i8_from_u8((uint64_t)x >> ((uint32_t)n & 63u)); }
static inline int64_t ir_shr_i8(int64_t x, int32_t n)
{
    uint32_t count = (uint32_t)n & 63u;

    return x < 0 ? ~(~x >> count) : x >> count;
}

static inline float ir_add_r4(float x, float y) { return x + y; }
static inline float ir_sub_r4(float x, float y) { return x - y; }
static inline float ir_mul_r4(float x, float y) { return x * y; }
static inline float ir_div_r4(float x, float y) { return x / y; }
static inline float ir_rem_r4(float x, float y) { return fmodf(x, y); }
static inline float ir_neg_r4(float x) { return -x; }
static inline double ir_add_r8(double x, double y) { return x + y; }
static inline double ir_sub_r8(double x, double y) { return x - y; }
static inline double ir_mul_r8(double x, double y) { return x * y; }
static inline double ir_div_r8(double x, double y) { return x / y; }
static inline double ir_rem_r8(double x, double y) { return fmod(x, y); }
static inline double ir_neg_r8(double x) { return -x; }

/* Division and remainder (III.3.31-32, III.3.55-56): a zero divisor throws DivideByZeroException; the minimum value
 * divided by -1 throws OverflowException for div and, as on .NET, for rem. */
#define IR_DIVISION(rep, T, UT, MIN)                                                                                    \
    static inline int ir_div_##rep(T x, T y, T *result)                                                                \
    {                                                                                                                  \
        if (y == 0) {                                                                                                  \
            return IR_ARITH_DIVIDE_BY_ZERO;                                                                            \
        }                                                                                                              \
        if (y == -1) {                                                                                                 \
            if (x == MIN) {                                                                                            \
                return IR_ARITH_OVERFLOW;                                                                              \
            }                                                                                                          \
            *result = -x;                                                                                              \
            return IR_ARITH_OK;                                                                                        \
        }                                                                                                              \
        *result = x / y;                                                                                               \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_rem_##rep(T x, T y, T *result)                                                                \
    {                                                                                                                  \
        if (y == 0) {                                                                                                  \
            return IR_ARITH_DIVIDE_BY_ZERO;                                                                            \
        }                                                                                                              \
        if (y == -1) {                                                                                                 \
            if (x == MIN) {                                                                                            \
                return IR_ARITH_OVERFLOW;                                                                              \
            }                                                                                                          \
            *result = 0;                                                                                               \
            return IR_ARITH_OK;                                                                                        \
        }                                                                                                              \
        *result = x % y;                                                                                               \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_div_un_##rep(T x, T y, T *result)                                                             \
    {                                                                                                                  \
        if (y == 0) {                                                                                                  \
            return IR_ARITH_DIVIDE_BY_ZERO;                                                                            \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned((UT)x / (UT)y);                                                             \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_rem_un_##rep(T x, T y, T *result)                                                             \
    {                                                                                                                  \
        if (y == 0) {                                                                                                  \
            return IR_ARITH_DIVIDE_BY_ZERO;                                                                            \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned((UT)x % (UT)y);                                                             \
        return IR_ARITH_OK;                                                                                            \
    }

/* Overflow-checked addition, subtraction and multiplication (III.3.2, III.3.74, III.3.43): the operands are signed, or
 * unsigned for the .un forms; the exact result must fit. */
#define IR_OVERFLOW_ARITHMETIC(rep, T, UT, MIN, MAX, UMAX)                                                              \
    static inline int ir_add_ovf_##rep(T x, T y, T *result)                                                            \
    {                                                                                                                  \
        if ((y > 0 && x > MAX - y) || (y < 0 && x < MIN - y)) {                                                        \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = x + y;                                                                                               \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_sub_ovf_##rep(T x, T y, T *result)                                                            \
    {                                                                                                                  \
        if ((y < 0 && x > MAX + y) || (y > 0 && x < MIN + y)) {                                                        \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = x - y;                                                                                               \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_mul_ovf_##rep(T x, T y, T *result)                                                            \
    {                                                                                                                  \
        if (x != 0 && y != 0) {                                                                                        \
            if (x > 0 ? (y > 0 ? x > MAX / y : y < MIN / x) : (y > 0 ? x < MIN / y : (x == MIN || y == MIN || -x > MAX / -y))) { \
                return IR_ARITH_OVERFLOW;                                                                              \
            }                                                                                                          \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned((UT)x * (UT)y);                                                             \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_add_ovf_un_##rep(T x, T y, T *result)                                                         \
    {                                                                                                                  \
        UT sum = (UT)x + (UT)y;                                                                                        \
                                                                                                                       \
        if (sum < (UT)x) {                                                                                             \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned(sum);                                                                       \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_sub_ovf_un_##rep(T x, T y, T *result)                                                         \
    {                                                                                                                  \
        if ((UT)x < (UT)y) {                                                                                           \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned((UT)x - (UT)y);                                                             \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_mul_ovf_un_##rep(T x, T y, T *result)                                                         \
    {                                                                                                                  \
        if ((UT)x != 0 && (UT)y > UMAX / (UT)x) {                                                                      \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_##rep##_from_unsigned((UT)x * (UT)y);                                                             \
        return IR_ARITH_OK;                                                                                            \
    }

#define ir_i4_from_unsigned ir_i4_from_u4
#define ir_i8_from_unsigned ir_i8_from_u8
IR_DIVISION(i4, int32_t, uint32_t, INT32_MIN)
IR_DIVISION(i8, int64_t, uint64_t, INT64_MIN)
IR_OVERFLOW_ARITHMETIC(i4, int32_t, uint32_t, INT32_MIN, INT32_MAX, UINT32_MAX)
IR_OVERFLOW_ARITHMETIC(i8, int64_t, uint64_t, INT64_MIN, INT64_MAX, UINT64_MAX)

/* Branch and comparison conditions (Table III.4). On integers the .un forms compare unsigned; on floats they are also
 * true when either operand is NaN (unordered), and the other forms are false then. */
#define IR_INTEGER_CONDITIONS(rep, T, UT)                                                                               \
    static inline int ir_beq_##rep(T x, T y) { return x == y; }                                                       \
    static inline int ir_bne_un_##rep(T x, T y) { return x != y; }                                                    \
    static inline int ir_bge_##rep(T x, T y) { return x >= y; }                                                       \
    static inline int ir_bgt_##rep(T x, T y) { return x > y; }                                                        \
    static inline int ir_ble_##rep(T x, T y) { return x <= y; }                                                       \
    static inline int ir_blt_##rep(T x, T y) { return x < y; }                                                        \
    static inline int ir_bge_un_##rep(T x, T y) { return (UT)x >= (UT)y; }                                            \
    static inline int ir_bgt_un_##rep(T x, T y) { return (UT)x > (UT)y; }                                             \
    static inline int ir_ble_un_##rep(T x, T y) { return (UT)x <= (UT)y; }                                            \
    static inline int ir_blt_un_##rep(T x, T y) { return (UT)x < (UT)y; }

#define IR_FLOAT_CONDITIONS(rep, T)                                                                                     \
    static inline int ir_beq_##rep(T x, T y) { return x == y; }                                                       \
    static inline int ir_bne_un_##rep(T x, T y) { return !(x == y); }                                                 \
    static inline int ir_bge_##rep(T x, T y) { return x >= y; }                                                       \
    static inline int ir_bgt_##rep(T x, T y) { return x > y; }                                                        \
    static inline int ir_ble_##rep(T x, T y) { return x <= y; }                                                       \
    static inline int ir_blt_##rep(T x, T y) { return x < y; }                                                        \
    static inline int ir_bge_un_##rep(T x, T y) { return !(x < y); }                                                  \
    static inline int ir_bgt_un_##rep(T x, T y) { return !(x <= y); }                                                 \
    static inline int ir_ble_un_##rep(T x, T y) { return !(x > y); }                                                  \
    static inline int ir_blt_un_##rep(T x, T y) { return !(x >= y); }

IR_INTEGER_CONDITIONS(i4, int32_t, uint32_t)
IR_INTEGER_CONDITIONS(i8, int64_t, uint64_t)
IR_FLOAT_CONDITIONS(r4, float)
IR_FLOAT_CONDITIONS(r8, double)

/* Small integers: widening loads from their homes and truncating stores (III.1.6, Table III.9). */
static inline int32_t ir_ld_i1(int8_t x) { return x; }
static inline int32_t ir_ld_u1(uint8_t x) { return x; }
static inline int32_t ir_ld_i2(int16_t x) { return x; }
static inline int32_t ir_ld_u2(uint16_t x) { return x; }
static inline uint8_t ir_st_1(int32_t x) { return (uint8_t)((uint32_t)x & 0xFFu); }
static inline uint16_t ir_st_2(int32_t x) { return (uint16_t)((uint32_t)x & 0xFFFFu); }

/* Integer targets of the conversions (Table III.8), from the source's bits as an unsigned 64-bit value (sign- or zero-
 * extended from the source as the conversion requires): truncation, then sign or zero extension to the stack type. */
static inline int32_t ir_int_i1(uint64_t u) { return ir_sx8((uint32_t)(u & 0xFFu)); }
static inline int32_t ir_int_u1(uint64_t u) { return (int32_t)(u & 0xFFu); }
static inline int32_t ir_int_i2(uint64_t u) { return ir_sx16((uint32_t)(u & 0xFFFFu)); }
static inline int32_t ir_int_u2(uint64_t u) { return (int32_t)(u & 0xFFFFu); }
static inline int32_t ir_int_i4(uint64_t u) { return ir_i4_from_u4((uint32_t)(u & 0xFFFFFFFFu)); }
static inline int32_t ir_int_u4(uint64_t u) { return ir_i4_from_u4((uint32_t)(u & 0xFFFFFFFFu)); }
static inline int64_t ir_int_i8(uint64_t u) { return ir_i8_from_u8(u); }
static inline int64_t ir_int_u8(uint64_t u) { return ir_i8_from_u8(u); }

/* Saturating float-to-integer conversions, as .NET converts (design 6.5): NaN gives 0, values beyond the range give
 * its end. Narrower targets saturate to int32 first, then truncate. */
static inline int32_t ir_saturate_i4(double v)
{
    if (v != v) {
        return 0;
    }
    if (v <= -2147483648.0) {
        return INT32_MIN;
    }
    if (v >= 2147483647.0) {
        return INT32_MAX;
    }
    return (int32_t)v;
}

static inline uint32_t ir_saturate_u4(double v)
{
    if (v != v || v <= 0.0) {
        return 0;
    }
    if (v >= 4294967295.0) {
        return UINT32_MAX;
    }
    return (uint32_t)v;
}

static inline int64_t ir_saturate_i8(double v)
{
    if (v != v) {
        return 0;
    }
    if (v <= -9223372036854775808.0) {
        return INT64_MIN;
    }
    if (v >= 9223372036854775808.0) {
        return INT64_MAX;
    }
    return (int64_t)v;
}

static inline uint64_t ir_saturate_u8(double v)
{
    if (v != v || v <= 0.0) {
        return 0;
    }
    if (v >= 18446744073709551616.0) {
        return UINT64_MAX;
    }
    return (uint64_t)v;
}

#define IR_INTEGER_SOURCE_CONVERSIONS(rep, T, UT)                                                                       \
    static inline int32_t ir_conv_##rep##_i1(T x) { return ir_int_i1((uint64_t)(UT)x); }                              \
    static inline int32_t ir_conv_##rep##_u1(T x) { return ir_int_u1((uint64_t)(UT)x); }                              \
    static inline int32_t ir_conv_##rep##_i2(T x) { return ir_int_i2((uint64_t)(UT)x); }                              \
    static inline int32_t ir_conv_##rep##_u2(T x) { return ir_int_u2((uint64_t)(UT)x); }                              \
    static inline int32_t ir_conv_##rep##_i4(T x) { return ir_int_i4((uint64_t)(UT)x); }                              \
    static inline int32_t ir_conv_##rep##_u4(T x) { return ir_int_u4((uint64_t)(UT)x); }                              \
    static inline int64_t ir_conv_##rep##_i8(T x) { return (int64_t)x; }                                              \
    static inline int64_t ir_conv_##rep##_u8(T x) { return ir_int_u8((uint64_t)(UT)x); }                              \
    static inline float ir_conv_##rep##_r4(T x) { return (float)x; }                                                  \
    static inline double ir_conv_##rep##_r8(T x) { return (double)x; }                                               \
    static inline double ir_conv_##rep##_run(T x) { return (double)(UT)x; }

IR_INTEGER_SOURCE_CONVERSIONS(i4, int32_t, uint32_t)
IR_INTEGER_SOURCE_CONVERSIONS(i8, int64_t, uint64_t)

#define IR_FLOAT_SOURCE_CONVERSIONS(rep, T)                                                                             \
    static inline int32_t ir_conv_##rep##_i1(T x) { return ir_int_i1((uint64_t)(uint32_t)ir_saturate_i4(x)); }         \
    static inline int32_t ir_conv_##rep##_u1(T x) { return ir_int_u1((uint64_t)(uint32_t)ir_saturate_i4(x)); }         \
    static inline int32_t ir_conv_##rep##_i2(T x) { return ir_int_i2((uint64_t)(uint32_t)ir_saturate_i4(x)); }         \
    static inline int32_t ir_conv_##rep##_u2(T x) { return ir_int_u2((uint64_t)(uint32_t)ir_saturate_i4(x)); }         \
    static inline int32_t ir_conv_##rep##_i4(T x) { return ir_saturate_i4(x); }                                       \
    static inline int32_t ir_conv_##rep##_u4(T x) { return ir_i4_from_u4(ir_saturate_u4(x)); }                        \
    static inline int64_t ir_conv_##rep##_i8(T x) { return ir_saturate_i8(x); }                                       \
    static inline int64_t ir_conv_##rep##_u8(T x) { return ir_i8_from_u8(ir_saturate_u8(x)); }                        \
    static inline float ir_conv_##rep##_r4(T x) { return (float)x; }                                                  \
    static inline double ir_conv_##rep##_r8(T x) { return (double)x; }

IR_FLOAT_SOURCE_CONVERSIONS(r4, float)
IR_FLOAT_SOURCE_CONVERSIONS(r8, double)

/* Overflow-checked conversions (III.3.19, III.3.20): the ranges of each integer target, as a signed minimum, an
 * unsigned maximum, and the open interval of float values whose truncation fits (exact in double; for int64 the lower
 * bound is the double just below -2^63). */
#define IR_INTEGER_TARGETS(X)                                                                                           \
    X(i1, int32_t, -128, 127u, -129.0, 128.0)                                                                         \
    X(u1, int32_t, 0, 255u, -1.0, 256.0)                                                                              \
    X(i2, int32_t, -32768, 32767u, -32769.0, 32768.0)                                                                 \
    X(u2, int32_t, 0, 65535u, -1.0, 65536.0)                                                                          \
    X(i4, int32_t, INT32_MIN, 2147483647u, -2147483649.0, 2147483648.0)                                               \
    X(u4, int32_t, 0, 4294967295u, -1.0, 4294967296.0)                                                                \
    X(i8, int64_t, INT64_MIN, 9223372036854775807u, -9223372036854777856.0, 9223372036854775808.0)                     \
    X(u8, int64_t, 0, UINT64_MAX, -1.0, 18446744073709551616.0)

#define IR_CHECKED_CONVERSIONS(target, RT, SMIN, UMAX, FLOW, FHIGH)                                                     \
    static inline int ir_conv_ovf_i8_##target(int64_t s, RT *result)                                                  \
    {                                                                                                                  \
        if (s < (int64_t)(SMIN) || (s > 0 && (uint64_t)s > (uint64_t)(UMAX))) {                                        \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_int_##target((uint64_t)s);                                                                        \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_conv_ovf_i8un_##target(int64_t x, RT *result)                                                \
    {                                                                                                                  \
        if ((uint64_t)x > (uint64_t)(UMAX)) {                                                                          \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_int_##target((uint64_t)x);                                                                        \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_conv_ovf_i4_##target(int32_t x, RT *result) { return ir_conv_ovf_i8_##target(x, result); }   \
    static inline int ir_conv_ovf_i4un_##target(int32_t x, RT *result)                                                \
    {                                                                                                                  \
        return ir_conv_ovf_i8un_##target((int64_t)(uint32_t)x, result);                                                \
    }                                                                                                                  \
    static inline int ir_conv_ovf_r8_##target(double v, RT *result)                                                   \
    {                                                                                                                  \
        if (!(v > (FLOW) && v < (FHIGH))) {                                                                            \
            return IR_ARITH_OVERFLOW;                                                                                  \
        }                                                                                                              \
        *result = ir_int_##target(v >= 0.0 ? (uint64_t)v : (uint64_t)(int64_t)v);                                    \
        return IR_ARITH_OK;                                                                                            \
    }                                                                                                                  \
    static inline int ir_conv_ovf_r4_##target(float v, RT *result) { return ir_conv_ovf_r8_##target(v, result); }

IR_INTEGER_TARGETS(IR_CHECKED_CONVERSIONS)

#endif /* IRON_IR_ARITH_H */
