// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Number.Formatting.cs
// (adapted for IronNet: char only, strings built through StringBuilder; floating-point digits come from the native
// FormatDigits, which produces the digits .NET's Dragon4 and Grisu produce, and the default decimal conversion of
// integers runs natively too).

using System.Globalization;
using System.Runtime.CompilerServices;
using System.Text;

namespace System
{
    internal static partial class Number
    {
        private const int DoubleMaxRoundTripDigits = 17;
        private const int DoublePrecisionCustomFormat = 15;
        private const int SingleMaxRoundTripDigits = 9;
        private const int SinglePrecisionCustomFormat = 7;

        // The decimal digits of value (positive, finite, non-zero), see src/corlib/floating.c: precision -1 asks for
        // the shortest round-trip digits (as a Single when isSingle); otherwise the value correctly rounded to
        // precision significant digits, or to precision fractional digits. Returns the digit count; the digits end
        // with a zero byte and are worth 0.digits * 10^scale.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern int FormatDigits(double value, bool isSingle, int precision, bool isSignificantDigits, byte[] digits, out int scale);

        // The decimal digits of value with '-' before a negative value, natively.
        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern string Int64ToDecStrInvariant(long value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern string UInt64ToDecStr(ulong value);

        internal const int DecimalPrecision = 29; // Decimal.DecCalc also uses this value

        public static string FormatDecimal(decimal value, string format, NumberFormatInfo info)
        {
            format = format ?? string.Empty;
            char fmt = ParseFormatSpecifier(format, out int digits);

            NumberBuffer number = new NumberBuffer(NumberBufferKind.Decimal, DecimalNumberBufferLength);

            DecimalToNumber(ref value, number);

            return NumberToStringWithFormat(number, fmt, digits, format, info);
        }

        internal static void DecimalToNumber(ref decimal d, NumberBuffer number)
        {
            byte[] buffer = number.Digits;
            number.DigitsCount = DecimalPrecision;
            number.IsNegative = decimal.IsNegative(d);

            int p = DecimalPrecision;
            while ((d.Mid | d.High) != 0)
            {
                p = UInt32ToDecChars(buffer, p, decimal.DecDivMod1E9(ref d), 9);
            }
            p = UInt32ToDecChars(buffer, p, d.Low, 0);

            int i = DecimalPrecision - p;

            number.DigitsCount = i;
            number.Scale = i - d.Scale;

            int dst = 0;
            while (--i >= 0)
            {
                buffer[dst++] = buffer[p++];
            }
            buffer[dst] = (byte)'\0';
        }

        // Writes the decimal digits of value before index end of buffer, at least digits of them, and returns the index
        // of the first one.
        private static int UInt32ToDecChars(byte[] buffer, int end, uint value, int digits)
        {
            while (--digits >= 0 || value != 0)
            {
                uint remainder = value % 10;
                value /= 10;
                buffer[--end] = (byte)(remainder + '0');
            }
            return end;
        }

        internal static char GetHexBase(char fmt)
        {
            // 'X' produces uppercase hexadecimal digits and 'x' lowercase ones.
            return (char)(fmt - ('X' - 'A' + 10));
        }

        private static int GetFloatingPointMaxDigitsAndPrecision(char fmt, ref int precision, NumberFormatInfo info, out bool isSignificantDigits)
        {
            if (fmt == 0)
            {
                isSignificantDigits = true;
                return precision;
            }

            int maxDigits = precision;

            switch (fmt | 0x20)
            {
                case 'c':
                    if (precision == -1)
                    {
                        precision = info.CurrencyDecimalDigits;
                    }
                    isSignificantDigits = false;
                    break;

                case 'e':
                    if (precision == -1)
                    {
                        precision = DefaultPrecisionExponentialFormat;
                    }
                    precision++;
                    isSignificantDigits = true;
                    break;

                case 'f':
                case 'n':
                    if (precision == -1)
                    {
                        precision = info.NumberDecimalDigits;
                    }
                    isSignificantDigits = false;
                    break;

                case 'g':
                    if (precision == 0)
                    {
                        precision = -1;
                    }
                    isSignificantDigits = true;
                    break;

                case 'p':
                    if (precision == -1)
                    {
                        precision = info.PercentDecimalDigits;
                    }
                    precision += 2;
                    isSignificantDigits = false;
                    break;

                case 'r':
                    precision = -1;
                    isSignificantDigits = true;
                    break;

                default:
                    throw new FormatException(SR.Argument_BadFormatSpecifier);
            }

            return maxDigits;
        }

        public static string FormatDouble(double value, string format, NumberFormatInfo info)
        {
            return FormatFloat(value, false, format, info);
        }

        public static string FormatSingle(float value, string format, NumberFormatInfo info)
        {
            return FormatFloat(value, true, format, info);
        }

        private static string FormatFloat(double value, bool isSingle, string format, NumberFormatInfo info)
        {
            if (!double.IsFinite(value))
            {
                if (double.IsNaN(value))
                {
                    return info.NaNSymbol;
                }

                return double.IsNegative(value) ? info.NegativeInfinitySymbol : info.PositiveInfinitySymbol;
            }

            format = format ?? string.Empty;
            char fmt = ParseFormatSpecifier(format, out int precision);
            if (fmt == '\0')
            {
                precision = isSingle ? SinglePrecisionCustomFormat : DoublePrecisionCustomFormat;
            }

            NumberBuffer number = new NumberBuffer(NumberBufferKind.FloatingPoint, DoubleNumberBufferLength);
            number.IsNegative = double.IsNegative(value);

            int nMaxDigits = GetFloatingPointMaxDigitsAndPrecision(fmt, ref precision, info, out bool isSignificantDigits);

            if (value != 0)
            {
                number.DigitsCount = FormatDigits(Math.Abs(value), isSingle, precision, isSignificantDigits, number.Digits, out number.Scale);
            }

            StringBuilder vlb = new StringBuilder();
            if (fmt != 0)
            {
                if (precision == -1)
                {
                    // The shortest round-trip digits keep the usual layout up to the maximum precision ("-60", not
                    // "-6E+01").
                    nMaxDigits = Math.Max(number.DigitsCount, isSingle ? SingleMaxRoundTripDigits : DoubleMaxRoundTripDigits);
                }
                NumberToString(vlb, number, fmt, nMaxDigits, info);
            }
            else
            {
                NumberToStringFormat(vlb, number, format, info);
            }
            return vlb.ToString();
        }

        public static string FormatInt32(int value, int hexMask, string format, IFormatProvider provider)
        {
            if (string.IsNullOrEmpty(format))
            {
                return value >= 0 ? UInt32ToDecStr((uint)value) : NegativeInt64ToDecStr(value, -1, NumberFormatInfo.GetInstance(provider));
            }

            char fmt = ParseFormatSpecifier(format, out int digits);
            char fmtUpper = (char)(fmt & 0xFFDF);
            if (fmtUpper == 'G' ? digits < 1 : fmtUpper == 'D')
            {
                return value >= 0 ? UInt32ToDecStr((uint)value, digits) : NegativeInt64ToDecStr(value, digits, NumberFormatInfo.GetInstance(provider));
            }
            else if (fmtUpper == 'X')
            {
                return UInt64ToHexStr((uint)(value & hexMask), GetHexBase(fmt), digits);
            }
            else if (fmtUpper == 'B')
            {
                return UInt64ToBinaryStr((uint)(value & hexMask), digits);
            }
            else
            {
                NumberFormatInfo info = NumberFormatInfo.GetInstance(provider);
                NumberBuffer number = new NumberBuffer(NumberBufferKind.Integer, Int32NumberBufferLength);
                UInt64ToNumber(value < 0 ? (ulong)(-(long)value) : (ulong)value, value < 0, number);
                return NumberToStringWithFormat(number, fmt, digits, format, info);
            }
        }

        public static string FormatUInt32(uint value, string format, IFormatProvider provider)
        {
            if (string.IsNullOrEmpty(format))
            {
                return UInt32ToDecStr(value);
            }

            char fmt = ParseFormatSpecifier(format, out int digits);
            char fmtUpper = (char)(fmt & 0xFFDF);
            if (fmtUpper == 'G' ? digits < 1 : fmtUpper == 'D')
            {
                return UInt32ToDecStr(value, digits);
            }
            else if (fmtUpper == 'X')
            {
                return UInt64ToHexStr(value, GetHexBase(fmt), digits);
            }
            else if (fmtUpper == 'B')
            {
                return UInt64ToBinaryStr(value, digits);
            }
            else
            {
                NumberFormatInfo info = NumberFormatInfo.GetInstance(provider);
                NumberBuffer number = new NumberBuffer(NumberBufferKind.Integer, UInt32NumberBufferLength);
                UInt64ToNumber(value, false, number);
                return NumberToStringWithFormat(number, fmt, digits, format, info);
            }
        }

        public static string FormatInt64(long value, string format, IFormatProvider provider)
        {
            if (string.IsNullOrEmpty(format))
            {
                return value >= 0 ? UInt64ToDecStr((ulong)value) : NegativeInt64ToDecStr(value, -1, NumberFormatInfo.GetInstance(provider));
            }

            char fmt = ParseFormatSpecifier(format, out int digits);
            char fmtUpper = (char)(fmt & 0xFFDF);
            if (fmtUpper == 'G' ? digits < 1 : fmtUpper == 'D')
            {
                return value >= 0 ? UInt64ToDecStr((ulong)value, digits) : NegativeInt64ToDecStr(value, digits, NumberFormatInfo.GetInstance(provider));
            }
            else if (fmtUpper == 'X')
            {
                return UInt64ToHexStr((ulong)value, GetHexBase(fmt), digits);
            }
            else if (fmtUpper == 'B')
            {
                return UInt64ToBinaryStr((ulong)value, digits);
            }
            else
            {
                NumberFormatInfo info = NumberFormatInfo.GetInstance(provider);
                NumberBuffer number = new NumberBuffer(NumberBufferKind.Integer, Int64NumberBufferLength);
                UInt64ToNumber(value < 0 ? 0ul - (ulong)value : (ulong)value, value < 0, number);
                return NumberToStringWithFormat(number, fmt, digits, format, info);
            }
        }

        public static string FormatUInt64(ulong value, string format, IFormatProvider provider)
        {
            if (string.IsNullOrEmpty(format))
            {
                return UInt64ToDecStr(value);
            }

            char fmt = ParseFormatSpecifier(format, out int digits);
            char fmtUpper = (char)(fmt & 0xFFDF);
            if (fmtUpper == 'G' ? digits < 1 : fmtUpper == 'D')
            {
                return UInt64ToDecStr(value, digits);
            }
            else if (fmtUpper == 'X')
            {
                return UInt64ToHexStr(value, GetHexBase(fmt), digits);
            }
            else if (fmtUpper == 'B')
            {
                return UInt64ToBinaryStr(value, digits);
            }
            else
            {
                NumberFormatInfo info = NumberFormatInfo.GetInstance(provider);
                NumberBuffer number = new NumberBuffer(NumberBufferKind.Integer, UInt64NumberBufferLength);
                UInt64ToNumber(value, false, number);
                return NumberToStringWithFormat(number, fmt, digits, format, info);
            }
        }

        private static string NumberToStringWithFormat(NumberBuffer number, char fmt, int digits, string format, NumberFormatInfo info)
        {
            StringBuilder vlb = new StringBuilder();
            if (fmt != 0)
            {
                NumberToString(vlb, number, fmt, digits, info);
            }
            else
            {
                NumberToStringFormat(vlb, number, format, info);
            }
            return vlb.ToString();
        }

        // The digits of an integer magnitude, without leading zeros (none for 0).
        private static void UInt64ToNumber(ulong value, bool isNegative, NumberBuffer number)
        {
            number.IsNegative = isNegative;
            byte[] digits = number.Digits;
            int count = 0;
            for (ulong rest = value; rest != 0; rest /= 10)
            {
                count++;
            }
            int index = count;
            digits[index] = (byte)'\0';
            while (value != 0)
            {
                digits[--index] = (byte)('0' + (int)(value % 10));
                value /= 10;
            }
            number.DigitsCount = count;
            number.Scale = count;
        }

        public static string Int32ToDecStr(int value)
        {
            return value >= 0 ? UInt32ToDecStr((uint)value) : NegativeInt64ToDecStr(value, -1, NumberFormatInfo.CurrentInfo);
        }

        public static string Int64ToDecStr(long value)
        {
            return value >= 0 ? UInt64ToDecStr((ulong)value) : NegativeInt64ToDecStr(value, -1, NumberFormatInfo.CurrentInfo);
        }

        internal static string UInt32ToDecStr(uint value)
        {
            return UInt64ToDecStr(value);
        }

        internal static string UInt32ToDecStr(uint value, int digits)
        {
            return UInt64ToDecStr(value, digits);
        }

        internal static string UInt64ToDecStr(ulong value, int digits)
        {
            string text = UInt64ToDecStr(value);
            return digits > text.Length ? text.PadLeft(digits, '0') : text;
        }

        private static string NegativeInt64ToDecStr(long value, int digits, NumberFormatInfo info)
        {
            if (digits <= 1 && info.HasInvariantNumberSigns)
            {
                return Int64ToDecStrInvariant(value);
            }

            return info.NegativeSign + UInt64ToDecStr(0ul - (ulong)value, digits);
        }

        private static string UInt64ToHexStr(ulong value, char hexBase, int digits)
        {
            if (digits < 1)
            {
                digits = 1;
            }

            int count = 1;
            for (ulong rest = value >> 4; rest != 0; rest >>= 4)
            {
                count++;
            }

            int length = Math.Max(digits, count);
            char[] buffer = new char[length];
            for (int i = length - 1; i >= 0; i--)
            {
                int digit = (int)(value & 0xF);
                buffer[i] = (char)(digit < 10 ? '0' + digit : hexBase + digit);
                value >>= 4;
            }
            return new string(buffer);
        }

        private static string UInt64ToBinaryStr(ulong value, int digits)
        {
            if (digits < 1)
            {
                digits = 1;
            }

            int count = 1;
            for (ulong rest = value >> 1; rest != 0; rest >>= 1)
            {
                count++;
            }

            int length = Math.Max(digits, count);
            char[] buffer = new char[length];
            for (int i = length - 1; i >= 0; i--)
            {
                buffer[i] = (char)('0' + (int)(value & 1));
                value >>= 1;
            }
            return new string(buffer);
        }
    }
}
