// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Char.cs
// (adapted for IronNet: classification through the CharUnicodeInfo tables, with an ASCII fast path).

using System.Globalization;

namespace System
{
    public struct Char : IComparable, IConvertible, IComparable<char>, IEquatable<char>
    {
        public const char MaxValue = (char)0xFFFF;
        public const char MinValue = (char)0x00;

        private const int UNICODE_PLANE00_END = 0x00ffff;
        private const int UNICODE_PLANE01_START = 0x10000;
        private const int UNICODE_PLANE16_END = 0x10ffff;

        public override int GetHashCode()
        {
            return (int)this | ((int)this << 16);
        }

        public override bool Equals(object obj)
        {
            if (!(obj is char))
            {
                return false;
            }
            return this == (char)obj;
        }

        public bool Equals(char obj)
        {
            return this == obj;
        }

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is char))
            {
                throw new ArgumentException(SR.Arg_MustBeChar);
            }

            return this - (char)value;
        }

        public int CompareTo(char value)
        {
            return this - value;
        }

        public override string ToString()
        {
            return ToString(this);
        }

        public string ToString(IFormatProvider provider)
        {
            return ToString(this);
        }

        public static string ToString(char c)
        {
            return new string(c, 1);
        }

        public static char Parse(string s)
        {
            ArgumentNullException.ThrowIfNull(s);
            if (s.Length != 1)
            {
                throw new FormatException(SR.Format_NeedSingleChar);
            }
            return s[0];
        }

        public static bool TryParse(string s, out char result)
        {
            if (s == null || s.Length != 1)
            {
                result = '\0';
                return false;
            }
            result = s[0];
            return true;
        }

        public static bool IsAscii(char c)
        {
            return c <= '\x007f';
        }

        public static bool IsBetween(char c, char minInclusive, char maxInclusive)
        {
            return (uint)(c - minInclusive) <= (uint)(maxInclusive - minInclusive);
        }

        public static bool IsAsciiLetter(char c)
        {
            return (uint)((c | 0x20) - 'a') <= 'z' - 'a';
        }

        public static bool IsAsciiLetterLower(char c)
        {
            return IsBetween(c, 'a', 'z');
        }

        public static bool IsAsciiLetterUpper(char c)
        {
            return IsBetween(c, 'A', 'Z');
        }

        public static bool IsAsciiDigit(char c)
        {
            return IsBetween(c, '0', '9');
        }

        public static bool IsAsciiLetterOrDigit(char c)
        {
            return IsAsciiLetter(c) | IsBetween(c, '0', '9');
        }

        public static bool IsAsciiHexDigit(char c)
        {
            return IsBetween(c, '0', '9') || IsBetween((char)(c | 0x20), 'a', 'f');
        }

        public static bool IsAsciiHexDigitUpper(char c)
        {
            return IsBetween(c, '0', '9') || IsBetween(c, 'A', 'F');
        }

        public static bool IsAsciiHexDigitLower(char c)
        {
            return IsBetween(c, '0', '9') || IsBetween(c, 'a', 'f');
        }

        private static void CheckStringIndex(string s, int index)
        {
            ArgumentNullException.ThrowIfNull(s);
            if ((uint)index >= (uint)s.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(index));
            }
        }

        public static bool IsDigit(char c)
        {
            if (IsAscii(c))
            {
                return c >= '0' && c <= '9';
            }
            return CharUnicodeInfo.GetUnicodeCategory(c) == UnicodeCategory.DecimalDigitNumber;
        }

        public static bool IsDigit(string s, int index)
        {
            CheckStringIndex(s, index);
            return CharUnicodeInfo.GetUnicodeCategoryInternal(s, index) == UnicodeCategory.DecimalDigitNumber;
        }

        internal static bool CheckLetter(UnicodeCategory uc)
        {
            return uc <= UnicodeCategory.OtherLetter;
        }

        public static bool IsLetter(char c)
        {
            if (IsAscii(c))
            {
                return (uint)((c | 0x20) - 'a') <= 'z' - 'a';
            }
            return CheckLetter(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsLetter(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckLetter(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        public static bool IsWhiteSpace(char c)
        {
            if (IsAscii(c))
            {
                return c == ' ' || (c >= '\x0009' && c <= '\x000d');
            }
            return CharUnicodeInfo.GetIsWhiteSpace(c);
        }

        public static bool IsWhiteSpace(string s, int index)
        {
            CheckStringIndex(s, index);
            return IsWhiteSpace(s[index]);
        }

        public static bool IsUpper(char c)
        {
            if (IsAscii(c))
            {
                return c >= 'A' && c <= 'Z';
            }
            return CharUnicodeInfo.GetUnicodeCategory(c) == UnicodeCategory.UppercaseLetter;
        }

        public static bool IsUpper(string s, int index)
        {
            CheckStringIndex(s, index);
            return CharUnicodeInfo.GetUnicodeCategoryInternal(s, index) == UnicodeCategory.UppercaseLetter;
        }

        public static bool IsLower(char c)
        {
            if (IsAscii(c))
            {
                return c >= 'a' && c <= 'z';
            }
            return CharUnicodeInfo.GetUnicodeCategory(c) == UnicodeCategory.LowercaseLetter;
        }

        public static bool IsLower(string s, int index)
        {
            CheckStringIndex(s, index);
            return CharUnicodeInfo.GetUnicodeCategoryInternal(s, index) == UnicodeCategory.LowercaseLetter;
        }

        internal static bool CheckPunctuation(UnicodeCategory uc)
        {
            return uc >= UnicodeCategory.ConnectorPunctuation && uc <= UnicodeCategory.OtherPunctuation;
        }

        public static bool IsPunctuation(char c)
        {
            return CheckPunctuation(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsPunctuation(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckPunctuation(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        internal static bool CheckLetterOrDigit(UnicodeCategory uc)
        {
            return CheckLetter(uc) || uc == UnicodeCategory.DecimalDigitNumber;
        }

        public static bool IsLetterOrDigit(char c)
        {
            return CheckLetterOrDigit(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsLetterOrDigit(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckLetterOrDigit(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        public static char ToUpper(char c, CultureInfo culture)
        {
            ArgumentNullException.ThrowIfNull(culture);
            return culture.TextInfo.ToUpper(c);
        }

        public static char ToUpper(char c)
        {
            return CultureInfo.CurrentCulture.TextInfo.ToUpper(c);
        }

        public static char ToUpperInvariant(char c)
        {
            return TextInfo.Invariant.ToUpper(c);
        }

        public static char ToLower(char c, CultureInfo culture)
        {
            ArgumentNullException.ThrowIfNull(culture);
            return culture.TextInfo.ToLower(c);
        }

        public static char ToLower(char c)
        {
            return CultureInfo.CurrentCulture.TextInfo.ToLower(c);
        }

        public static char ToLowerInvariant(char c)
        {
            return TextInfo.Invariant.ToLower(c);
        }

        // C0 controls (U+0000..U+001F) and C1 controls (U+007F..U+009F).
        public static bool IsControl(char c)
        {
            return (((uint)c + 1) & ~0x80u) <= 0x20u;
        }

        public static bool IsControl(string s, int index)
        {
            CheckStringIndex(s, index);
            return IsControl(s[index]);
        }

        internal static bool CheckNumber(UnicodeCategory uc)
        {
            return uc >= UnicodeCategory.DecimalDigitNumber && uc <= UnicodeCategory.OtherNumber;
        }

        public static bool IsNumber(char c)
        {
            if (IsAscii(c))
            {
                return c >= '0' && c <= '9';
            }
            return CheckNumber(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsNumber(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckNumber(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        internal static bool CheckSeparator(UnicodeCategory uc)
        {
            return uc >= UnicodeCategory.SpaceSeparator && uc <= UnicodeCategory.ParagraphSeparator;
        }

        public static bool IsSeparator(char c)
        {
            return CheckSeparator(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsSeparator(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckSeparator(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        public static bool IsSurrogate(char c)
        {
            return c >= CharUnicodeInfo.HIGH_SURROGATE_START && c <= CharUnicodeInfo.LOW_SURROGATE_END;
        }

        public static bool IsSurrogate(string s, int index)
        {
            CheckStringIndex(s, index);
            return IsSurrogate(s[index]);
        }

        internal static bool CheckSymbol(UnicodeCategory uc)
        {
            return uc >= UnicodeCategory.MathSymbol && uc <= UnicodeCategory.OtherSymbol;
        }

        public static bool IsSymbol(char c)
        {
            return CheckSymbol(CharUnicodeInfo.GetUnicodeCategory(c));
        }

        public static bool IsSymbol(string s, int index)
        {
            CheckStringIndex(s, index);
            return CheckSymbol(CharUnicodeInfo.GetUnicodeCategoryInternal(s, index));
        }

        public static UnicodeCategory GetUnicodeCategory(char c)
        {
            return CharUnicodeInfo.GetUnicodeCategory(c);
        }

        public static UnicodeCategory GetUnicodeCategory(string s, int index)
        {
            CheckStringIndex(s, index);
            return CharUnicodeInfo.GetUnicodeCategoryInternal(s, index);
        }

        public static double GetNumericValue(char c)
        {
            return CharUnicodeInfo.GetNumericValue(c);
        }

        public static double GetNumericValue(string s, int index)
        {
            CheckStringIndex(s, index);
            return CharUnicodeInfo.GetNumericValue(s, index);
        }

        public static bool IsHighSurrogate(char c)
        {
            return c >= CharUnicodeInfo.HIGH_SURROGATE_START && c <= CharUnicodeInfo.HIGH_SURROGATE_END;
        }

        public static bool IsHighSurrogate(string s, int index)
        {
            CheckStringIndex(s, index);
            return IsHighSurrogate(s[index]);
        }

        public static bool IsLowSurrogate(char c)
        {
            return c >= CharUnicodeInfo.LOW_SURROGATE_START && c <= CharUnicodeInfo.LOW_SURROGATE_END;
        }

        public static bool IsLowSurrogate(string s, int index)
        {
            CheckStringIndex(s, index);
            return IsLowSurrogate(s[index]);
        }

        public static bool IsSurrogatePair(string s, int index)
        {
            CheckStringIndex(s, index);
            if (index + 1 < s.Length)
            {
                return IsSurrogatePair(s[index], s[index + 1]);
            }
            return false;
        }

        public static bool IsSurrogatePair(char highSurrogate, char lowSurrogate)
        {
            return IsHighSurrogate(highSurrogate) && IsLowSurrogate(lowSurrogate);
        }

        public static string ConvertFromUtf32(int utf32)
        {
            if ((uint)utf32 > UNICODE_PLANE16_END || (utf32 >= CharUnicodeInfo.HIGH_SURROGATE_START && utf32 <= CharUnicodeInfo.LOW_SURROGATE_END))
            {
                throw new ArgumentOutOfRangeException(nameof(utf32), SR.ArgumentOutOfRange_InvalidUTF32);
            }

            if (utf32 <= UNICODE_PLANE00_END)
            {
                return new string((char)utf32, 1);
            }

            utf32 -= UNICODE_PLANE01_START;
            char[] pair = new char[2];
            pair[0] = (char)((utf32 / 0x400) + CharUnicodeInfo.HIGH_SURROGATE_START);
            pair[1] = (char)((utf32 % 0x400) + CharUnicodeInfo.LOW_SURROGATE_START);
            return new string(pair);
        }

        public static int ConvertToUtf32(char highSurrogate, char lowSurrogate)
        {
            uint highSurrogateOffset = (uint)highSurrogate - CharUnicodeInfo.HIGH_SURROGATE_START;
            uint lowSurrogateOffset = (uint)lowSurrogate - CharUnicodeInfo.LOW_SURROGATE_START;

            if ((highSurrogateOffset | lowSurrogateOffset) > CharUnicodeInfo.HIGH_SURROGATE_RANGE)
            {
                if (highSurrogateOffset > CharUnicodeInfo.HIGH_SURROGATE_RANGE)
                {
                    throw new ArgumentOutOfRangeException(nameof(highSurrogate), SR.ArgumentOutOfRange_InvalidHighSurrogate);
                }
                throw new ArgumentOutOfRangeException(nameof(lowSurrogate), SR.ArgumentOutOfRange_InvalidLowSurrogate);
            }

            return ((int)highSurrogateOffset << 10) + (lowSurrogate - CharUnicodeInfo.LOW_SURROGATE_START) + (0x40 << 10);
        }

        public static int ConvertToUtf32(string s, int index)
        {
            ArgumentNullException.ThrowIfNull(s);
            if ((uint)index >= (uint)s.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLess);
            }

            int temp1 = s[index] - CharUnicodeInfo.HIGH_SURROGATE_START;
            if ((uint)temp1 <= 0x7ff)
            {
                bool invalidIsLow = true;
                if (temp1 <= 0x3ff)
                {
                    if ((uint)(index + 1) < (uint)s.Length)
                    {
                        int temp2 = s[index + 1] - CharUnicodeInfo.LOW_SURROGATE_START;
                        if ((uint)temp2 <= 0x3ff)
                        {
                            return (temp1 * 0x400) + temp2 + UNICODE_PLANE01_START;
                        }
                    }

                    invalidIsLow = false;
                }

                throw new ArgumentException(SR.Format(invalidIsLow ? SR.Argument_InvalidLowSurrogate : SR.Argument_InvalidHighSurrogate, index), nameof(s));
            }

            return s[index];
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Char;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Char", "Boolean"));
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            return this;
        }

        sbyte IConvertible.ToSByte(IFormatProvider provider)
        {
            return Convert.ToSByte(this);
        }

        byte IConvertible.ToByte(IFormatProvider provider)
        {
            return Convert.ToByte(this);
        }

        short IConvertible.ToInt16(IFormatProvider provider)
        {
            return Convert.ToInt16(this);
        }

        ushort IConvertible.ToUInt16(IFormatProvider provider)
        {
            return Convert.ToUInt16(this);
        }

        int IConvertible.ToInt32(IFormatProvider provider)
        {
            return Convert.ToInt32(this);
        }

        uint IConvertible.ToUInt32(IFormatProvider provider)
        {
            return Convert.ToUInt32(this);
        }

        long IConvertible.ToInt64(IFormatProvider provider)
        {
            return Convert.ToInt64(this);
        }

        ulong IConvertible.ToUInt64(IFormatProvider provider)
        {
            return Convert.ToUInt64(this);
        }

        float IConvertible.ToSingle(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Char", "Single"));
        }

        double IConvertible.ToDouble(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Char", "Double"));
        }

        decimal IConvertible.ToDecimal(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Char", "Decimal"));
        }

        DateTime IConvertible.ToDateTime(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Char", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
