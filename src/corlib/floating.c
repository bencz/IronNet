/*
 * IronNet CLR Interpreter
 * corlib/floating.c - digit generation for System.Number (Single and Double formatting)
 *
 * The managed Number class lays out the text (format strings, separators, exponents); this file only produces the
 * decimal digits of a binary floating-point value, as .NET's Dragon4/Grisu do:
 *   - shortest: the fewest significant digits that read back as the same value (the closest such string when there
 *     are several), with Single values checked as Single;
 *   - significant: the value correctly rounded to N significant digits, ties to even;
 *   - fractional: the value correctly rounded to N digits after the decimal point, ties to even; when the first
 *     significant digit lies beyond that position it is kept as the rounding digit (or becomes a 1 one place up
 *     when it rounds), as Dragon4 does.
 * The exact decimal expansion comes from the C library's "%.*e" conversion, which ISO C requires to be correctly
 * rounded for these precisions and which glibc, musl, the BSD libcs and the UCRT print exactly. Only digits and the
 * exponent are read from its output, so the locale's decimal separator does not matter.
 */

#include "iron/corlib.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A double has at most 767 significant decimal digits; one more for rounding and one for the terminator. */
#define IRON_DOUBLE_DIGITS_MAX 767
#define IRON_DIGIT_BUFFER_SIZE (IRON_DOUBLE_DIGITS_MAX + 2)

/* Decimal digits and exponent of value (positive, finite, non-zero) rounded to significant_digits digits:
 * digits[0..count) are ASCII, *exponent is the power of ten of the first digit. */
static iron_u32 exact_digits(double value, int significant_digits, char *digits, int *exponent)
{
    char text[IRON_DIGIT_BUFFER_SIZE + 32];
    const char *cursor;
    iron_u32 count;
    int written;

    written = snprintf(text, sizeof(text), "%.*e", significant_digits - 1, value);
    if (written < 0 || (size_t)written >= sizeof(text)) {
        return 0;
    }

    count = 0;
    for (cursor = text; *cursor && *cursor != 'e' && *cursor != 'E'; cursor++) {
        if (*cursor >= '0' && *cursor <= '9') {
            digits[count++] = *cursor;
        }
    }
    *exponent = (*cursor) ? (int)strtol(cursor + 1, NULL, 10) : 0;
    return count;
}

/* Whether the digit string d[0..count) * 10^(exponent - count + 1) reads back as value (as a float when single). */
static iron_bool reads_back(const char *d, iron_u32 count, int exponent, double value, iron_bool single)
{
    char text[64];
    iron_u32 index;
    double parsed;

    /* An integer mantissa and a decimal exponent: no decimal separator, so no locale dependence. */
    for (index = 0; index < count; index++) {
        text[index] = d[index];
    }
    snprintf(text + count, sizeof(text) - count, "e%d", exponent - (int)count + 1);
    if (single) {
        return strtof(text, NULL) == (float)value;
    }
    parsed = strtod(text, NULL);
    return parsed == value;
}

/* Adds one unit in the last place of d[0..*count); a carry out of the first digit becomes "1" one exponent up. */
static void increment_digits(char *d, iron_u32 *count, int *exponent)
{
    iron_u32 index = *count;

    while (index > 0) {
        index--;
        if (d[index] != '9') {
            d[index]++;
            return;
        }
        d[index] = '0';
    }
    d[0] = '1';
    for (index = 1; index < *count; index++) {
        d[index] = '0';
    }
    (*exponent)++;
}

/* Subtracts one unit in the last place; the caller guarantees the result has the same number of digits. */
static void decrement_digits(char *d, iron_u32 count)
{
    iron_u32 index = count;

    while (index > 0) {
        index--;
        if (d[index] != '0') {
            d[index]--;
            return;
        }
        d[index] = '9';
    }
}

/* The shortest digit string that reads back as value; among strings of that length, the one closest to it.
 *
 * A string that reads back lies within half an ulp of value, at most 2^-p times value for a normal value (p = 53 for a
 * double, 24 for a float), while consecutive P-digit decimals around value are at least 10^-P times value apart. For
 * P = 15 (double) and P = 6 (float), 2^-p is less than half that spacing, so a string of at most P digits that reads
 * back, padded with zeros to P digits, is the correctly rounded P-digit value. Hence when the P-digit rounding reads
 * back it is the shortest string (once its trailing zeros are removed), and when it does not, no string of P digits or
 * fewer does. Subnormal values have fewer significant bits, so their search starts at one digit. */
static iron_u32 shortest_digits(double value, iron_bool single, char *digits, int *exponent)
{
    char exact[IRON_DIGIT_BUFFER_SIZE];
    int exact_exponent = 0;
    iron_u32 exact_count = 0;
    int first_precision = value < (single ? (double)FLT_MIN : DBL_MIN) ? 1 : (single ? 6 : 15);
    int precision;
    int max_precision = single ? 9 : 17;

    for (precision = first_precision; precision <= max_precision; precision++) {
        char candidate[24];
        int candidate_exponent;
        iron_u32 count;
        int comparison;
        iron_u32 index;

        count = exact_digits(value, precision, candidate, &candidate_exponent);
        if (count == 0) {
            break;
        }
        if (reads_back(candidate, count, candidate_exponent, value, single)) {
            memcpy(digits, candidate, count);
            *exponent = candidate_exponent;
            return count;
        }

        /* Near a power of two the rounding interval is asymmetric: the neighbour on the far side of value may read
         * back although the closest string does not. Compare the candidate with the exact expansion to find it. No
         * neighbour of the first precision of a normal value reads back (see above). */
        if (precision == first_precision && first_precision > 1) {
            continue;
        }
        if (exact_count == 0) {
            exact_count = exact_digits(value, IRON_DOUBLE_DIGITS_MAX, exact, &exact_exponent);
            if (exact_count == 0) {
                break;
            }
        }
        comparison = candidate_exponent > exact_exponent ? 1 : 0;
        for (index = 0; comparison == 0 && index < exact_count; index++) {
            char c = index < count ? candidate[index] : '0';
            comparison = (c > exact[index]) - (c < exact[index]);
        }
        if (comparison < 0) {
            increment_digits(candidate, &count, &candidate_exponent);
        } else if (comparison > 0 && !(count == 1 && candidate[0] == '1')) {
            decrement_digits(candidate, count);
        } else {
            continue;
        }
        if (reads_back(candidate, count, candidate_exponent, value, single)) {
            memcpy(digits, candidate, count);
            *exponent = candidate_exponent;
            return count;
        }
    }

    return exact_digits(value, max_precision, digits, exponent);
}

/* Whether d[0..count) is a 1 followed by zeros. */
static iron_bool is_power_of_ten(const char *d, iron_u32 count)
{
    iron_u32 index;

    if (count == 0 || d[0] != '1') {
        return IRON_FALSE;
    }
    for (index = 1; index < count; index++) {
        if (d[index] != '0') {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* The digits of value rounded to fraction_digits places after the decimal point (see the file comment). */
static iron_u32 fractional_digits(double value, int fraction_digits, char *digits, int *exponent)
{
    char exact[IRON_DIGIT_BUFFER_SIZE];
    char probe[24];
    int probe_exponent;
    iron_u32 probe_count;
    int exact_exponent;
    iron_u32 exact_count;
    iron_u32 index;
    iron_bool rest_non_zero;
    long significant;

    /* The 17-digit rounding has the exponent of the exact value unless it rounded up to a power of ten; when the first
     * significant digit is inside the requested places, that exponent is all the rounding needs. */
    probe_count = exact_digits(value, DBL_DECIMAL_DIG, probe, &probe_exponent);
    if (probe_count != 0 && !is_power_of_ten(probe, probe_count)) {
        significant = (long)probe_exponent + 1 + fraction_digits;
        if (significant > 0) {
            return exact_digits(value, significant > IRON_DOUBLE_DIGITS_MAX ? IRON_DOUBLE_DIGITS_MAX : (int)significant, digits, exponent);
        }
    }

    exact_count = exact_digits(value, IRON_DOUBLE_DIGITS_MAX, exact, &exact_exponent);
    while (exact_count > 1 && exact[exact_count - 1] == '0') {
        exact_count--;
    }

    significant = (long)exact_exponent + 1 + fraction_digits;
    if (significant <= 0) {
        rest_non_zero = IRON_FALSE;
        for (index = 1; index < exact_count; index++) {
            rest_non_zero = rest_non_zero || exact[index] != '0';
        }
        if (exact[0] > '5' || (exact[0] == '5' && rest_non_zero)) {
            digits[0] = '1';
            *exponent = exact_exponent + 1;
        } else {
            digits[0] = exact[0];
            *exponent = exact_exponent;
        }
        return 1;
    }
    if (significant > IRON_DOUBLE_DIGITS_MAX) {
        significant = IRON_DOUBLE_DIGITS_MAX;
    }
    return exact_digits(value, (int)significant, digits, exponent);
}

/* Number.FormatDigits(double value, bool isSingle, int precision, bool isSignificantDigits, byte[] digits, out int scale)
 * value is positive, finite and non-zero; precision -1 asks for the shortest round-trip digits. Writes the digits
 * (trailing zeros removed) and a NUL to digits, the decimal scale (exponent of the first digit + 1) to scale, and
 * returns the digit count. */
iron_result_t icall_Number_FormatDigits(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char digits[IRON_DIGIT_BUFFER_SIZE];
    void *buffer;
    void *scale_address;
    double value;
    iron_bool single;
    int precision;
    iron_bool significant;
    int exponent;
    iron_u32 count;
    iron_i32 scale;

    (void)ctx;
    if (!args || arg_count < 6 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.FormatDigits requires six arguments");
    }

    value = args[0].value.f64;
    single = args[1].value.i32 != 0;
    precision = args[2].value.i32;
    significant = args[3].value.i32 != 0;
    buffer = iron_corlib_object_argument(&args[4]);
    scale_address = iron_corlib_pointer_argument(&args[5]);
    if (!buffer || !scale_address || iron_array_get_element_size(buffer) != 1 || iron_array_get_length(buffer) < IRON_DIGIT_BUFFER_SIZE) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.FormatDigits requires a digit buffer and a scale location");
    }
    if (!(value > 0.0) || !isfinite(value)) {
        return IRON_ERROR(IRON_ERR_ARGUMENT_OUT_OF_RANGE, "Number.FormatDigits requires a positive finite value");
    }

    if (precision < 0) {
        count = shortest_digits(value, single, digits, &exponent);
    } else if (significant) {
        count = exact_digits(value, precision < IRON_DOUBLE_DIGITS_MAX ? (precision == 0 ? 1 : precision) : IRON_DOUBLE_DIGITS_MAX, digits, &exponent);
    } else {
        count = fractional_digits(value, precision, digits, &exponent);
    }
    if (count == 0) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Floating-point digit generation failed");
    }
    while (count > 1 && digits[count - 1] == '0') {
        count--;
    }

    memcpy(iron_array_get_data(buffer), digits, count);
    ((iron_u8 *)iron_array_get_data(buffer))[count] = 0;
    scale = exponent + 1;
    memcpy(scale_address, &scale, sizeof(scale));
    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)count;
    return IRON_SUCCESS;
}

/* Number.DigitsToDouble(byte[] digits, int count, int exponent, bool isSingle): the value digits[0..count) *
 * 10^exponent rounded to the nearest double (float when isSingle, rounded once from the decimal value). The text
 * has an integer mantissa and an exponent, so strtod's locale-dependent decimal separator does not matter. */
iron_result_t icall_Number_DigitsToDouble(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char text[IRON_DIGIT_BUFFER_SIZE + 32];
    const iron_u8 *digits;
    void *buffer;
    iron_i32 count;
    iron_i32 exponent;
    iron_i32 index;

    (void)ctx;
    if (!args || arg_count < 4 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.DigitsToDouble requires four arguments");
    }

    buffer = iron_corlib_object_argument(&args[0]);
    count = args[1].value.i32;
    exponent = args[2].value.i32;
    if (!buffer || iron_array_get_element_size(buffer) != 1 || count <= 0 || count > IRON_DIGIT_BUFFER_SIZE ||
        (iron_u32)count > iron_array_get_length(buffer)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.DigitsToDouble requires a digit buffer and a digit count");
    }

    digits = (const iron_u8 *)iron_array_get_const_data(buffer);
    for (index = 0; index < count; index++) {
        if (digits[index] < '0' || digits[index] > '9') {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Number.DigitsToDouble requires decimal digits");
        }
        text[index] = (char)digits[index];
    }
    snprintf(text + count, sizeof(text) - (size_t)count, "e%d", (int)exponent);

    result->type = IRON_VAL_F64;
    result->value.f64 = args[3].value.i32 != 0 ? (double)strtof(text, NULL) : strtod(text, NULL);
    return IRON_SUCCESS;
}
