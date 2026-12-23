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
 * Every result comes from exact decimal expansions computed here (a binary value k * 2^q is an integer, or k * 5^-q
 * shifted by -q decimal places), never from the C library's conversions, whose rounding beyond 17 digits differs
 * between C libraries (msvcrt prints zeros there). Parsing starts from strtod and corrects its result against the
 * exact rounding interval, so it does not depend on strtod being correctly rounded either.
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

/* A non-negative integer in base 10^9 limbs, least significant first: large enough for k * 5^1076 with k < 2^55 (770
 * digits), the largest expansion needed (the lower rounding boundary of the smallest normal double). */
#define IRON_BIG_LIMBS 96
#define IRON_BIG_BASE 1000000000u
#define IRON_BIG_LIMB_DIGITS 9
#define IRON_EXPANSION_SIZE (IRON_BIG_LIMBS * IRON_BIG_LIMB_DIGITS)

typedef struct iron_big_decimal {
    iron_u32 limbs[IRON_BIG_LIMBS];
    iron_u32 count;
} iron_big_decimal;

/* Multiplies by factor (at most 2^31); false when the result does not fit. */
static iron_bool big_multiply(iron_big_decimal *big, iron_u32 factor)
{
    iron_u64 carry = 0;
    iron_u32 index;

    for (index = 0; index < big->count; index++) {
        iron_u64 product = (iron_u64)big->limbs[index] * factor + carry;
        big->limbs[index] = (iron_u32)(product % IRON_BIG_BASE);
        carry = product / IRON_BIG_BASE;
    }
    while (carry != 0) {
        if (big->count == IRON_BIG_LIMBS) {
            return IRON_FALSE;
        }
        big->limbs[big->count++] = (iron_u32)(carry % IRON_BIG_BASE);
        carry /= IRON_BIG_BASE;
    }
    return IRON_TRUE;
}

/* The exact decimal digits of mantissa * 2^binary_exponent (mantissa non-zero), without trailing zeros: digits[0..count)
 * with *exponent the power of ten of the first digit; 0 when it does not fit. */
static iron_u32 binary_expansion(iron_u64 mantissa, int binary_exponent, char *digits, int *exponent)
{
    iron_big_decimal big;
    iron_u32 count = 0;
    iron_u32 index;
    int scale = 0;

    big.count = 0;
    while (mantissa != 0) {
        big.limbs[big.count++] = (iron_u32)(mantissa % IRON_BIG_BASE);
        mantissa /= IRON_BIG_BASE;
    }
    if (big.count == 0) {
        return 0;
    }
    if (binary_exponent >= 0) {
        while (binary_exponent > 0) {
            int step = binary_exponent < 31 ? binary_exponent : 31;
            if (!big_multiply(&big, (iron_u32)1 << step)) {
                return 0;
            }
            binary_exponent -= step;
        }
    } else {
        /* k * 2^-n = k * 5^n / 10^n; 5^13 is the largest power of five below 2^31. */
        int remaining = -binary_exponent;
        scale = binary_exponent;
        while (remaining > 0) {
            int step = remaining < 13 ? remaining : 13;
            iron_u32 factor = 1;
            int power;
            for (power = 0; power < step; power++) {
                factor *= 5;
            }
            if (!big_multiply(&big, factor)) {
                return 0;
            }
            remaining -= step;
        }
    }

    for (index = big.count; index > 0; index--) {
        iron_u32 limb = big.limbs[index - 1];
        char text[IRON_BIG_LIMB_DIGITS];
        int position;
        for (position = IRON_BIG_LIMB_DIGITS - 1; position >= 0; position--) {
            text[position] = (char)('0' + limb % 10);
            limb /= 10;
        }
        position = 0;
        if (index == big.count) {
            while (position < IRON_BIG_LIMB_DIGITS - 1 && text[position] == '0') {
                position++;
            }
        }
        for (; position < IRON_BIG_LIMB_DIGITS; position++) {
            digits[count++] = text[position];
        }
    }
    *exponent = (int)count - 1 + scale;
    while (count > 1 && digits[count - 1] == '0') {
        count--;
    }
    return count;
}

/* value (non-negative, finite) as mantissa * 2^binary_exponent in the format of a double, or of a float when single,
 * where 2^binary_exponent is the unit in the last place; mantissa 0 for zero. */
static void decompose(double value, iron_bool single, iron_u64 *mantissa, int *binary_exponent)
{
    int bits = single ? FLT_MANT_DIG : DBL_MANT_DIG;
    int min_exponent = single ? FLT_MIN_EXP : DBL_MIN_EXP;
    int exponent;
    double fraction;

    if (value == 0.0) {
        *mantissa = 0;
        *binary_exponent = min_exponent - bits;
        return;
    }
    fraction = frexp(value, &exponent);
    if (exponent < min_exponent) {
        bits -= min_exponent - exponent;
    }
    *mantissa = (iron_u64)ldexp(fraction, bits);
    *binary_exponent = exponent - bits;
}

/* Sign of a - b for the decimals a[0..a_count) and b[0..b_count) whose first digits (non-zero) are worth
 * 10^a_exponent and 10^b_exponent. */
static int compare_decimals(const char *a, iron_u32 a_count, int a_exponent, const char *b, iron_u32 b_count, int b_exponent)
{
    iron_u32 index;
    iron_u32 count = a_count > b_count ? a_count : b_count;

    if (a_exponent != b_exponent) {
        return a_exponent > b_exponent ? 1 : -1;
    }
    for (index = 0; index < count; index++) {
        char x = index < a_count ? a[index] : '0';
        char y = index < b_count ? b[index] : '0';
        if (x != y) {
            return x > y ? 1 : -1;
        }
    }
    return 0;
}

/* Where the decimal d[0..count) (first digit non-zero, worth 10^exponent) lies against the values that round to value
 * (a double, or a float when single), ties to even: 0 inside, negative below, positive above. */
static int classify_decimal(const char *d, iron_u32 count, int exponent, double value, iron_bool single)
{
    char boundary[IRON_EXPANSION_SIZE];
    iron_u32 boundary_count;
    int boundary_exponent;
    iron_u64 mantissa;
    int binary_exponent;
    iron_bool even;
    int comparison;
    int bits = single ? FLT_MANT_DIG : DBL_MANT_DIG;

    decompose(value, single, &mantissa, &binary_exponent);
    even = (mantissa & 1) == 0;

    boundary_count = binary_expansion(2 * mantissa + 1, binary_exponent - 1, boundary, &boundary_exponent);
    if (boundary_count == 0) {
        return 0;
    }
    comparison = compare_decimals(d, count, exponent, boundary, boundary_count, boundary_exponent);
    if (comparison > 0 || (comparison == 0 && !even)) {
        return 1;
    }
    if (mantissa == 0) {
        return 0;
    }

    /* Below a normal power of two the next value down is half as far. */
    if (mantissa == (iron_u64)1 << (bits - 1) && binary_exponent > (single ? FLT_MIN_EXP : DBL_MIN_EXP) - bits) {
        boundary_count = binary_expansion(4 * mantissa - 1, binary_exponent - 2, boundary, &boundary_exponent);
    } else {
        boundary_count = binary_expansion(2 * mantissa - 1, binary_exponent - 1, boundary, &boundary_exponent);
    }
    if (boundary_count == 0) {
        return 0;
    }
    comparison = compare_decimals(d, count, exponent, boundary, boundary_count, boundary_exponent);
    if (comparison < 0 || (comparison == 0 && !even)) {
        return -1;
    }
    return 0;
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

/* Decimal digits and exponent of value (positive, finite) correctly rounded to significant_digits digits, ties to
 * even: digits[0..significant_digits) are ASCII (zero padded), *exponent is the power of ten of the first digit; 0
 * when the expansion fails. */
static iron_u32 exact_digits(double value, int significant_digits, char *digits, int *exponent)
{
    char expansion[IRON_EXPANSION_SIZE];
    iron_u32 expansion_count;
    iron_u32 count = (iron_u32)significant_digits;
    iron_u32 index;
    iron_u64 mantissa;
    int binary_exponent;
    iron_bool round_up = IRON_FALSE;

    decompose(value, IRON_FALSE, &mantissa, &binary_exponent);
    expansion_count = mantissa == 0 ? 0 : binary_expansion(mantissa, binary_exponent, expansion, exponent);
    if (expansion_count == 0 || significant_digits <= 0) {
        return 0;
    }

    for (index = 0; index < count; index++) {
        digits[index] = index < expansion_count ? expansion[index] : '0';
    }
    if (expansion_count > count) {
        char next = expansion[count];
        iron_bool rest_non_zero = expansion_count > count + 1;
        round_up = next > '5' || (next == '5' && (rest_non_zero || ((digits[count - 1] - '0') & 1) != 0));
    }
    if (round_up) {
        increment_digits(digits, &count, exponent);
    }
    return count;
}

/* Whether the digit string d[0..count) * 10^(exponent - count + 1) reads back as value (as a float when single). */
static iron_bool reads_back(const char *d, iron_u32 count, int exponent, double value, iron_bool single)
{
    return classify_decimal(d, count, exponent, value, single) == 0;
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
 * 10^exponent rounded to the nearest double (float when isSingle, rounded once from the decimal value), ties to even.
 * The text given to strtod has an integer mantissa and an exponent, so its locale's decimal separator does not
 * matter. */
iron_result_t icall_Number_DigitsToDouble(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    char text[IRON_DIGIT_BUFFER_SIZE + 32];
    const iron_u8 *digits;
    void *buffer;
    iron_i32 count;
    iron_i32 exponent;
    iron_i32 index;
    iron_i32 first;
    iron_bool single;
    double value;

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
    single = args[3].value.i32 != 0;
    value = single ? (double)strtof(text, NULL) : strtod(text, NULL);

    /* Corrects strtod's result to the correctly rounded one, a unit in the last place at a time. */
    first = 0;
    while (first < count && text[first] == '0') {
        first++;
    }
    if (first < count) {
        const char *significant = text + first;
        iron_u32 significant_count = (iron_u32)(count - first);
        int first_exponent = (int)exponent + (int)significant_count - 1;
        double largest = single ? (double)FLT_MAX : DBL_MAX;
        int step;

        if (isinf(value)) {
            value = classify_decimal(significant, significant_count, first_exponent, largest, single) > 0 ? HUGE_VAL : largest;
        }
        for (step = 0; step < 64 && !isinf(value); step++) {
            int position = classify_decimal(significant, significant_count, first_exponent, value, single);
            if (position == 0) {
                break;
            }
            if (position > 0) {
                value = value == largest ? HUGE_VAL : (single ? (double)nextafterf((float)value, FLT_MAX) : nextafter(value, DBL_MAX));
            } else {
                value = single ? (double)nextafterf((float)value, 0.0f) : nextafter(value, 0.0);
            }
        }
    }

    result->type = IRON_VAL_F64;
    result->value.f64 = value;
    return IRON_SUCCESS;
}
