// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Number.Parsing.cs
// (adapted for IronNet: integers in the styles of NumberStyles.Integer take .NET's TryParseBinaryIntegerStyle path over
// a ulong magnitude, and every other style goes through the general NumberBuffer path; the binary value of a decimal
// float string comes from the native DigitsToDouble, which rounds correctly as .NET's NumberToFloatingPointBits does).

using System.Globalization;
using System.Runtime.CompilerServices;

namespace System
{
    internal static partial class Number
    {
        private const int DoubleMaxDecimalExponent = 309;
        private const int DoubleMinDecimalExponent = -324;
        private const int SingleMaxDecimalExponent = 39;
        private const int SingleMinDecimalExponent = -45;

        // The value of digits[0..count) * 10^exponent rounded to the nearest double (or float when isSingle), ties to
        // even, by the C library's strtod/strtof (src/corlib/floating.c).
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern double DigitsToDouble(byte[] digits, int count, int exponent, bool isSingle);

        // Parses an integer of maxDigitCount decimal digits at most into its magnitude and sign; the caller checks the
        // range of its type. Hex and binary styles produce the bit pattern in magnitude.
        internal static ParsingStatus TryParseInteger(string value, NumberStyles styles, NumberFormatInfo info, int maxDigitCount, int bitCount,
                                                      bool isSigned, out ulong magnitude, out bool isNegative)
        {
            magnitude = 0;
            isNegative = false;

            if ((styles & NumberStyles.AllowHexSpecifier) != 0)
            {
                return TryParseHexOrBinary(value, styles, 4, bitCount, out magnitude);
            }

            if ((styles & NumberStyles.AllowBinarySpecifier) != 0)
            {
                return TryParseHexOrBinary(value, styles, 1, bitCount, out magnitude);
            }

            if ((styles & ~NumberStyles.Integer) == 0)
            {
                return TryParseIntegerStyle(value, styles, info, out magnitude, out isNegative);
            }

            NumberBuffer number = new NumberBuffer(NumberBufferKind.Integer, maxDigitCount + 1);
            if (!TryStringToNumber(value, styles, number, info))
            {
                return ParsingStatus.Failed;
            }

            int i = number.Scale;
            if ((i > maxDigitCount) || (i < number.DigitsCount) || (!isSigned && number.IsNegative) || number.HasNonZeroTail)
            {
                return ParsingStatus.Overflow;
            }

            ulong n = 0;
            int p = 0;
            while (--i >= 0)
            {
                if (n > ulong.MaxValue / 10)
                {
                    return ParsingStatus.Overflow;
                }

                n *= 10;
                if (number.Digits[p] != '\0')
                {
                    ulong newN = n + (ulong)(number.Digits[p++] - '0');
                    if (newN < n)
                    {
                        return ParsingStatus.Overflow;
                    }
                    n = newN;
                }
            }

            magnitude = n;
            isNegative = number.IsNegative && n != 0;
            return ParsingStatus.OK;
        }

        // Leading white space, a sign, decimal digits and trailing white space, as allowed by styles (a subset of
        // NumberStyles.Integer), then only zero characters. A format error takes precedence over an overflow.
        private static ParsingStatus TryParseIntegerStyle(string value, NumberStyles styles, NumberFormatInfo info, out ulong magnitude, out bool isNegative)
        {
            magnitude = 0;
            isNegative = false;

            int length = value.Length;
            if (length == 0)
            {
                return ParsingStatus.Failed;
            }

            int index = 0;
            char ch = value[0];
            if ((styles & NumberStyles.AllowLeadingWhite) != 0 && IsWhite(ch))
            {
                do
                {
                    if (++index >= length)
                    {
                        return ParsingStatus.Failed;
                    }
                    ch = value[index];
                }
                while (IsWhite(ch));
            }

            bool negative = false;
            if ((styles & NumberStyles.AllowLeadingSign) != 0)
            {
                int signLength = 0;
                if (info.HasInvariantNumberSigns)
                {
                    if (ch == '-' || ch == '+')
                    {
                        negative = ch == '-';
                        signLength = 1;
                    }
                }
                else if (info.AllowHyphenDuringParsing() && ch == '-')
                {
                    negative = true;
                    signLength = 1;
                }
                else
                {
                    string positiveSign = info.PositiveSign;
                    string negativeSign = info.NegativeSign;
                    if (StartsWithAt(value, index, positiveSign))
                    {
                        signLength = positiveSign.Length;
                    }
                    else if (StartsWithAt(value, index, negativeSign))
                    {
                        negative = true;
                        signLength = negativeSign.Length;
                    }
                }

                if (signLength != 0)
                {
                    index += signLength;
                    if (index >= length)
                    {
                        return ParsingStatus.Failed;
                    }
                    ch = value[index];
                }
            }

            if (!IsDigit(ch))
            {
                return ParsingStatus.Failed;
            }

            ulong answer = 0;
            bool overflow = false;
            while (index < length)
            {
                uint digit = (uint)(value[index] - '0');
                if (digit > 9)
                {
                    break;
                }
                if (answer > (ulong.MaxValue - digit) / 10)
                {
                    overflow = true;
                }
                else
                {
                    answer = answer * 10 + digit;
                }
                index++;
            }

            if (index < length)
            {
                if (IsWhite(value[index]))
                {
                    if ((styles & NumberStyles.AllowTrailingWhite) == 0)
                    {
                        return ParsingStatus.Failed;
                    }
                    do
                    {
                        index++;
                    }
                    while (index < length && IsWhite(value[index]));
                }

                if (!TrailingZeros(value, index))
                {
                    return ParsingStatus.Failed;
                }
            }

            if (overflow)
            {
                return ParsingStatus.Overflow;
            }

            magnitude = answer;
            isNegative = negative && answer != 0;
            return ParsingStatus.OK;
        }

        // Whether the non-empty sign occurs in value at index (ordinal).
        private static bool StartsWithAt(string value, int index, string sign)
        {
            return sign.Length != 0 && value.Length - index >= sign.Length && string.CompareOrdinal(value, index, sign, 0, sign.Length) == 0;
        }

        // Hexadecimal (4 bits per digit) or binary (1 bit) digits, with optional surrounding white space and trailing
        // zero characters; more significant digits than bitCount allows is an overflow, but a format error elsewhere in
        // the string takes precedence.
        private static ParsingStatus TryParseHexOrBinary(string value, NumberStyles styles, int bitsPerDigit, int bitCount, out ulong result)
        {
            result = 0;
            int index = 0;
            int length = value.Length;

            if ((styles & NumberStyles.AllowLeadingWhite) != 0)
            {
                while (index < length && IsWhite(value[index]))
                {
                    index++;
                }
            }

            int firstDigit = index;
            int significant = 0;
            ulong answer = 0;
            while (index < length)
            {
                int digit = DigitValue(value[index], bitsPerDigit);
                if (digit < 0)
                {
                    break;
                }
                if (answer != 0 || digit != 0)
                {
                    significant++;
                }
                answer = (answer << bitsPerDigit) | (uint)digit;
                index++;
            }

            if (index == firstDigit)
            {
                return ParsingStatus.Failed;
            }

            if (index < length && IsWhite(value[index]))
            {
                if ((styles & NumberStyles.AllowTrailingWhite) == 0)
                {
                    return ParsingStatus.Failed;
                }
                while (index < length && IsWhite(value[index]))
                {
                    index++;
                }
            }

            if (index < length && !TrailingZeros(value, index))
            {
                return ParsingStatus.Failed;
            }

            if (significant * bitsPerDigit > bitCount)
            {
                return ParsingStatus.Overflow;
            }

            result = answer;
            return ParsingStatus.OK;
        }

        private static int DigitValue(char c, int bitsPerDigit)
        {
            if (bitsPerDigit == 1)
            {
                return c == '0' || c == '1' ? c - '0' : -1;
            }
            if (c >= '0' && c <= '9')
            {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f')
            {
                return c - 'a' + 10;
            }
            if (c >= 'A' && c <= 'F')
            {
                return c - 'A' + 10;
            }
            return -1;
        }

        internal static bool TryParseFloat(string value, NumberStyles styles, NumberFormatInfo info, bool isSingle, out double result)
        {
            NumberBuffer number = new NumberBuffer(NumberBufferKind.FloatingPoint, isSingle ? SingleNumberBufferLength : DoubleNumberBufferLength);

            if (!TryStringToNumber(value, styles, number, info))
            {
                string valueTrim = value.Trim();
                string positiveInfinitySymbol = info.PositiveInfinitySymbol;

                if (string.Equals(valueTrim, positiveInfinitySymbol, StringComparison.OrdinalIgnoreCase))
                {
                    result = double.PositiveInfinity;
                    return true;
                }

                if (string.Equals(valueTrim, info.NegativeInfinitySymbol, StringComparison.OrdinalIgnoreCase))
                {
                    result = double.NegativeInfinity;
                    return true;
                }

                string nanSymbol = info.NaNSymbol;

                if (string.Equals(valueTrim, nanSymbol, StringComparison.OrdinalIgnoreCase))
                {
                    result = double.NaN;
                    return true;
                }

                string positiveSign = info.PositiveSign;

                if (valueTrim.StartsWith(positiveSign, StringComparison.OrdinalIgnoreCase))
                {
                    valueTrim = valueTrim.Substring(positiveSign.Length);

                    if (string.Equals(valueTrim, positiveInfinitySymbol, StringComparison.OrdinalIgnoreCase))
                    {
                        result = double.PositiveInfinity;
                        return true;
                    }
                    else if (string.Equals(valueTrim, nanSymbol, StringComparison.OrdinalIgnoreCase))
                    {
                        result = double.NaN;
                        return true;
                    }

                    result = 0;
                    return false;
                }

                string negativeSign = info.NegativeSign;

                if (valueTrim.StartsWith(negativeSign, StringComparison.OrdinalIgnoreCase))
                {
                    if (string.Equals(valueTrim.Substring(negativeSign.Length), nanSymbol, StringComparison.OrdinalIgnoreCase))
                    {
                        result = double.NaN;
                        return true;
                    }

                    if (info.AllowHyphenDuringParsing() && valueTrim.StartsWith('-') &&
                        string.Equals(valueTrim.Substring(1), nanSymbol, StringComparison.OrdinalIgnoreCase))
                    {
                        result = double.NaN;
                        return true;
                    }
                }

                result = 0;
                return false;
            }

            result = NumberToFloat(number, isSingle);
            return true;
        }

        private static double NumberToFloat(NumberBuffer number, bool isSingle)
        {
            double result;
            if ((number.DigitsCount == 0) || (number.Scale < (isSingle ? SingleMinDecimalExponent : DoubleMinDecimalExponent)))
            {
                result = 0;
            }
            else if (number.Scale > (isSingle ? SingleMaxDecimalExponent : DoubleMaxDecimalExponent))
            {
                result = double.PositiveInfinity;
            }
            else
            {
                int count = number.DigitsCount;
                if (number.HasNonZeroTail)
                {
                    // Digits were dropped past the buffer; a final non-zero digit keeps a value that sat exactly
                    // between two neighbours from rounding as a tie.
                    number.Digits[count++] = (byte)'1';
                }
                result = DigitsToDouble(number.Digits, count, number.Scale - count, isSingle);
            }

            return number.IsNegative ? -result : result;
        }

        internal static decimal ParseDecimal(string value, NumberStyles styles, NumberFormatInfo info)
        {
            ParsingStatus status = TryParseDecimal(value, styles, info, out decimal result);
            if (status != ParsingStatus.OK)
            {
                if (status == ParsingStatus.Failed)
                {
                    ThrowFormatException(value);
                }
                ThrowOverflowException(SR.Overflow_Decimal);
            }

            return result;
        }

        internal static bool TryNumberToDecimal(NumberBuffer number, ref decimal value)
        {
            byte[] digits = number.Digits;
            int p = 0;
            int e = number.Scale;
            bool sign = number.IsNegative;
            uint c = digits[p];
            if (c == 0)
            {
                // To avoid risking an app-compat issue with pre 4.5 (where some app was illegally using Reflection to examine the internal scale bits), we'll only force
                // the scale to 0 if the scale was previously positive (previously, such cases were unparsable to a bug.)
                value = new decimal(0, 0, 0, sign, (byte)(-e < 0 ? 0 : -e > 28 ? 28 : -e));
                return true;
            }

            if (e > DecimalPrecision)
                return false;

            ulong low64 = 0;
            while (e > -28)
            {
                e--;
                low64 *= 10;
                low64 += c - '0';
                c = digits[++p];
                if (low64 >= ulong.MaxValue / 10)
                    break;
                if (c == 0)
                {
                    while (e > 0)
                    {
                        e--;
                        low64 *= 10;
                        if (low64 >= ulong.MaxValue / 10)
                            break;
                    }
                    break;
                }
            }

            uint high = 0;
            while ((e > 0 || (c != 0 && e > -28)) &&
              (high < uint.MaxValue / 10 || (high == uint.MaxValue / 10 && (low64 < 0x99999999_99999999 || (low64 == 0x99999999_99999999 && c <= '5')))))
            {
                // multiply by 10
                ulong tmpLow = (uint)low64 * 10UL;
                ulong tmp64 = ((uint)(low64 >> 32) * 10UL) + (tmpLow >> 32);
                low64 = (uint)tmpLow + (tmp64 << 32);
                high = (uint)(tmp64 >> 32) + (high * 10);

                if (c != 0)
                {
                    c -= '0';
                    low64 += c;
                    if (low64 < c)
                        high++;
                    c = digits[++p];
                }
                e--;
            }

            if (c >= '5')
            {
                if ((c == '5') && ((low64 & 1) == 0))
                {
                    c = digits[++p];

                    bool hasZeroTail = !number.HasNonZeroTail;

                    // We might still have some additional digits, in which case they need
                    // to be considered as part of hasZeroTail. Some examples of this are:
                    //  * 3.0500000000000000000001e-27
                    //  * 3.05000000000000000000001e-27
                    // In these cases, we will have processed 3 and 0, and ended on 5. The
                    // buffer, however, will still contain a number of trailing zeros and
                    // a trailing non-zero number.

                    while ((c != 0) && hasZeroTail)
                    {
                        hasZeroTail &= c == '0';
                        c = digits[++p];
                    }

                    if (hasZeroTail)
                    {
                        // When the next digit is 5, the number is even, and all following
                        // digits are zero we don't need to round.
                        goto NoRounding;
                    }
                }

                if (++low64 == 0 && ++high == 0)
                {
                    low64 = 0x99999999_9999999A;
                    high = uint.MaxValue / 10;
                    e++;
                }
            }
        NoRounding:

            if (e > 0)
                return false;

            if (e <= -DecimalPrecision)
            {
                // Parsing a large scale zero can give you more precision than fits in the decimal.
                // This should only happen for actual zeros or very small numbers that round to zero.
                value = new decimal(0, 0, 0, sign, DecimalPrecision - 1);
            }
            else
            {
                value = new decimal((int)low64, (int)(low64 >> 32), (int)high, sign, (byte)-e);
            }
            return true;
        }

        internal static ParsingStatus TryParseDecimal(string value, NumberStyles styles, NumberFormatInfo info, out decimal result)
        {
            NumberBuffer number = new NumberBuffer(NumberBufferKind.Decimal, DecimalNumberBufferLength);

            result = 0;

            if (!TryStringToNumber(value, styles, number, info))
            {
                return ParsingStatus.Failed;
            }

            if (!TryNumberToDecimal(number, ref result))
            {
                return ParsingStatus.Overflow;
            }

            return ParsingStatus.OK;
        }

        internal static void ThrowOverflowException(string message)
        {
            throw new OverflowException(message);
        }

        internal static void ThrowFormatException(string value)
        {
            throw new FormatException(SR.Format(SR.Format_InvalidStringWithValue, value));
        }
    }
}
