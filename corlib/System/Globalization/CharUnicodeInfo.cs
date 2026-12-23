// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Globalization/CharUnicodeInfo.cs (adapted for IronNet: the tables are
// byte arrays read byte by byte, so the lookups do not depend on the host byte order).

namespace System.Globalization
{
    public static partial class CharUnicodeInfo
    {
        internal const char HIGH_SURROGATE_START = '\ud800';
        internal const char HIGH_SURROGATE_END = '\udbff';
        internal const char LOW_SURROGATE_START = '\udc00';
        internal const char LOW_SURROGATE_END = '\udfff';
        internal const int HIGH_SURROGATE_RANGE = 0x3FF;
        internal const int UNICODE_PLANE01_START = 0x10000;

        public static int GetDecimalDigitValue(char ch)
        {
            return GetDecimalDigitValueInternalNoBoundsCheck(ch);
        }

        public static int GetDecimalDigitValue(string s, int index)
        {
            CheckStringIndex(s, index);
            return GetDecimalDigitValueInternalNoBoundsCheck((uint)GetCodePointFromString(s, index));
        }

        private static int GetDecimalDigitValueInternalNoBoundsCheck(uint codePoint)
        {
            int rawValue = DigitValues[GetNumericGraphemeTableOffsetNoBoundsChecks(codePoint)];
            return (rawValue >> 4) - 1;
        }

        public static int GetDigitValue(char ch)
        {
            return GetDigitValueInternalNoBoundsCheck(ch);
        }

        public static int GetDigitValue(string s, int index)
        {
            CheckStringIndex(s, index);
            return GetDigitValueInternalNoBoundsCheck((uint)GetCodePointFromString(s, index));
        }

        private static int GetDigitValueInternalNoBoundsCheck(uint codePoint)
        {
            int rawValue = DigitValues[GetNumericGraphemeTableOffsetNoBoundsChecks(codePoint)];
            return (rawValue & 0xF) - 1;
        }

        // The high bit of each value in CategoriesValues marks a White_Space code point (all of them are in the BMP).
        internal static bool GetIsWhiteSpace(char ch)
        {
            return (CategoriesValues[GetCategoryCasingTableOffsetNoBoundsChecks(ch)] & 0x80) != 0;
        }

        public static double GetNumericValue(char ch)
        {
            return GetNumericValueNoBoundsCheck(ch);
        }

        public static double GetNumericValue(string s, int index)
        {
            CheckStringIndex(s, index);
            return GetNumericValueNoBoundsCheck((uint)GetCodePointFromString(s, index));
        }

        // NumericValues holds little-endian IEEE doubles.
        private static unsafe double GetNumericValueNoBoundsCheck(uint codePoint)
        {
            int offset = GetNumericGraphemeTableOffsetNoBoundsChecks(codePoint) * 8;
            ulong bits = 0;
            for (int i = 7; i >= 0; i--)
            {
                bits = (bits << 8) | NumericValues[offset + i];
            }
            return *(double*)&bits;
        }

        internal static char ToUpper(char codePoint)
        {
            return (char)(ReadDelta(UppercaseValues, GetCategoryCasingTableOffsetNoBoundsChecks(codePoint)) + codePoint);
        }

        internal static char ToLower(char codePoint)
        {
            return (char)(ReadDelta(LowercaseValues, GetCategoryCasingTableOffsetNoBoundsChecks(codePoint)) + codePoint);
        }

        // The mapping of a code point stays in its plane: the 16-bit delta applies to the low 16 bits.
        internal static uint ToUpper(uint codePoint)
        {
            int delta = ReadDelta(UppercaseValues, GetCategoryCasingTableOffsetNoBoundsChecks(codePoint));
            return (codePoint & 0xFFFF0000u) | (ushort)((uint)delta + codePoint);
        }

        internal static uint ToLower(uint codePoint)
        {
            int delta = ReadDelta(LowercaseValues, GetCategoryCasingTableOffsetNoBoundsChecks(codePoint));
            return (codePoint & 0xFFFF0000u) | (ushort)((uint)delta + codePoint);
        }

        // The casing tables hold little-endian signed 16-bit deltas, indexed by the category/casing offset.
        private static int ReadDelta(byte[] values, int offset)
        {
            return (short)(values[offset * 2] | (values[offset * 2 + 1] << 8));
        }

        public static UnicodeCategory GetUnicodeCategory(char ch)
        {
            return GetUnicodeCategoryNoBoundsChecks(ch);
        }

        public static UnicodeCategory GetUnicodeCategory(string s, int index)
        {
            CheckStringIndex(s, index);
            return GetUnicodeCategoryInternal(s, index);
        }

        internal static UnicodeCategory GetUnicodeCategory(int codePoint)
        {
            if ((uint)codePoint > 0x10FFFF)
            {
                throw new ArgumentOutOfRangeException(nameof(codePoint));
            }
            return GetUnicodeCategoryNoBoundsChecks((uint)codePoint);
        }

        internal static UnicodeCategory GetUnicodeCategoryInternal(string value, int index)
        {
            return GetUnicodeCategoryNoBoundsChecks((uint)GetCodePointFromString(value, index));
        }

        // The low 5 bits of each value in CategoriesValues are the UnicodeCategory.
        private static UnicodeCategory GetUnicodeCategoryNoBoundsChecks(uint codePoint)
        {
            return (UnicodeCategory)(CategoriesValues[GetCategoryCasingTableOffsetNoBoundsChecks(codePoint)] & 0x1F);
        }

        private static void CheckStringIndex(string s, int index)
        {
            if (s is null)
            {
                throw new ArgumentNullException(nameof(s));
            }
            if ((uint)index >= (uint)s.Length)
            {
                throw new ArgumentOutOfRangeException(nameof(index));
            }
        }

        // The code point at index, combining a surrogate pair when there is one; a lone surrogate is returned as is.
        private static int GetCodePointFromString(string s, int index)
        {
            int codePoint = s[index];
            int temp1 = codePoint - HIGH_SURROGATE_START;
            if ((uint)temp1 <= HIGH_SURROGATE_RANGE)
            {
                index++;
                if ((uint)index < (uint)s.Length)
                {
                    int temp2 = s[index] - LOW_SURROGATE_START;
                    if ((uint)temp2 <= HIGH_SURROGATE_RANGE)
                    {
                        codePoint = (temp1 << 10) + temp2 + UNICODE_PLANE01_START;
                    }
                }
            }

            return codePoint;
        }

        // Both table sets are 11:5:4 tries: the high 11 bits of the code point select a level-1 byte, the next 5 bits a
        // little-endian 16-bit level-2 entry, the low 4 bits the level-3 byte that indexes the values.
        private static int GetCategoryCasingTableOffsetNoBoundsChecks(uint codePoint)
        {
            return TrieLookup(CategoryCasingLevel1Index, CategoryCasingLevel2Index, CategoryCasingLevel3Index, codePoint);
        }

        private static int GetNumericGraphemeTableOffsetNoBoundsChecks(uint codePoint)
        {
            return TrieLookup(NumericGraphemeLevel1Index, NumericGraphemeLevel2Index, NumericGraphemeLevel3Index, codePoint);
        }

        private static int TrieLookup(byte[] level1, byte[] level2, byte[] level3, uint codePoint)
        {
            int index = level1[(int)(codePoint >> 9)];
            int level2Offset = (index << 6) + (int)((codePoint >> 3) & 0x3E);
            index = level2[level2Offset] | (level2[level2Offset + 1] << 8);
            return level3[(index << 4) + (int)(codePoint & 0x0F)];
        }
    }
}
