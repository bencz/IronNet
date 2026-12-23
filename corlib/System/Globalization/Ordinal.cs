// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Globalization/InvariantModeCasing.cs and Ordinal.cs (adapted for
// IronNet: the ignore-case operations of globalization-invariant mode, over strings and indices; runs of ASCII go
// through native SpanHelpers loops).

namespace System.Globalization
{
    // Ordinal ignore-case operations: code units compare equal when their simple uppercase mappings (CharUnicodeInfo)
    // are equal; a well-formed surrogate pair maps as one code point. Culture-sensitive operations use these too, since
    // the corlib runs in globalization-invariant mode.
    internal static class Ordinal
    {
        // The code point at index (a surrogate pair when well formed) and the number of code units it takes.
        private static uint GetScalar(string s, int index, int end, out int length)
        {
            char c = s[index];
            if (char.IsHighSurrogate(c) && index + 1 < end && char.IsLowSurrogate(s[index + 1]))
            {
                length = 2;
                return (uint)char.ConvertToUtf32(c, s[index + 1]);
            }

            length = 1;
            return c;
        }

        // The count of leading code units of strA[indexA..] and strB[indexB..], at most length, that are ASCII and equal
        // ignoring case (the native fast path; the Unicode loops below continue after it).
        private static unsafe int EqualsIgnoreCaseAsciiPrefix(string strA, int indexA, string strB, int indexB, int length)
        {
            fixed (char* a = strA)
            fixed (char* b = strB)
            {
                return SpanHelpers.EqualsIgnoreCaseAsciiPrefix(a + indexA, b + indexB, length);
            }
        }

        internal static int CompareIgnoreCase(string strA, int indexA, int lengthA, string strB, int indexB, int lengthB)
        {
            int length = Math.Min(lengthA, lengthB);
            int endA = indexA + lengthA;
            int endB = indexB + lengthB;
            int index = EqualsIgnoreCaseAsciiPrefix(strA, indexA, strB, indexB, length);

            while (index < length)
            {
                uint codePointA = GetScalar(strA, indexA + index, endA, out int codePointLengthA);
                uint codePointB = GetScalar(strB, indexB + index, endB, out int codePointLengthB);

                if (codePointA != codePointB)
                {
                    uint aUpper = CharUnicodeInfo.ToUpper(codePointA);
                    uint bUpper = CharUnicodeInfo.ToUpper(codePointB);
                    if (aUpper != bUpper)
                    {
                        return (int)aUpper - (int)bUpper;
                    }
                }

                index += codePointLengthA;
            }

            return lengthA - lengthB;
        }

        internal static bool EqualsIgnoreCase(string strA, int indexA, string strB, int indexB, int length)
        {
            return CompareIgnoreCase(strA, indexA, length, strB, indexB, length) == 0;
        }

        // Whether value matches source at position, comparing code units through their uppercase mappings (surrogate
        // pairs as whole code points).
        private static bool MatchesIgnoreCase(string source, int position, string value)
        {
            // Two ASCII code units are equal ignoring case only when equal or the same letter in both cases; rejecting
            // here keeps the native call off the positions of a search that fail at the first code unit.
            char first = value[0];
            char at = source[position];
            if (first != at && (first | at) < 0x80 && ((first | 0x20) != (at | 0x20) || (uint)((first | 0x20) - 'a') > 'z' - 'a'))
            {
                return false;
            }

            int valueIndex = EqualsIgnoreCaseAsciiPrefix(value, 0, source, position, value.Length);
            int sourceIndex = position + valueIndex;
            while (valueIndex < value.Length)
            {
                char v = value[valueIndex];
                char s = source[sourceIndex];
                if (char.IsHighSurrogate(v) && valueIndex + 1 < value.Length && char.IsLowSurrogate(value[valueIndex + 1]) &&
                    char.IsHighSurrogate(s) && sourceIndex + 1 < source.Length && char.IsLowSurrogate(source[sourceIndex + 1]))
                {
                    uint vUpper = CharUnicodeInfo.ToUpper((uint)char.ConvertToUtf32(v, value[valueIndex + 1]));
                    uint sUpper = CharUnicodeInfo.ToUpper((uint)char.ConvertToUtf32(s, source[sourceIndex + 1]));
                    if (vUpper != sUpper)
                    {
                        return false;
                    }

                    valueIndex += 2;
                    sourceIndex += 2;
                    continue;
                }

                if (v != s && CharUnicodeInfo.ToUpper(v) != CharUnicodeInfo.ToUpper(s))
                {
                    return false;
                }

                valueIndex++;
                sourceIndex++;
            }

            return true;
        }

        // The first match of value (not empty) in source[startIndex, startIndex + count), or -1.
        internal static int IndexOfIgnoreCase(string source, int startIndex, int count, string value)
        {
            int last = startIndex + count - value.Length;
            for (int position = startIndex; position <= last; position++)
            {
                if (MatchesIgnoreCase(source, position, value))
                {
                    return position;
                }
            }

            return -1;
        }

        // The last match of value (not empty) that lies in source[startIndex, startIndex + count), or -1.
        internal static int LastIndexOfIgnoreCase(string source, int startIndex, int count, string value)
        {
            for (int position = startIndex + count - value.Length; position >= startIndex; position--)
            {
                if (MatchesIgnoreCase(source, position, value))
                {
                    return position;
                }
            }

            return -1;
        }

        internal static string ToUpper(string s)
        {
            return ChangeCase(s, true);
        }

        internal static string ToLower(string s)
        {
            return ChangeCase(s, false);
        }

        private static unsafe string ChangeCase(string s, bool toUpper)
        {
            int length = s.Length;
            int first = 0;
            fixed (char* source = s)
            {
                while (first < length)
                {
                    if (source[first] < 0x80)
                    {
                        first += SpanHelpers.IndexOfAsciiCaseChange(source + first, length - first, toUpper);
                    }
                    if (first == length)
                    {
                        break;
                    }

                    uint codePoint = GetScalar(s, first, length, out int codePointLength);
                    uint mapped = toUpper ? CharUnicodeInfo.ToUpper(codePoint) : CharUnicodeInfo.ToLower(codePoint);
                    if (mapped != codePoint)
                    {
                        break;
                    }
                    first += codePointLength;
                }
            }

            if (first == length)
            {
                return s;
            }

            string result = string.FastAllocateString(length);
            fixed (char* source = s)
            fixed (char* destination = result)
            {
                SpanHelpers.CopyChars(destination, source, first);
                int index = first;
                while (index < length)
                {
                    if (source[index] < 0x80)
                    {
                        index += SpanHelpers.ChangeCaseAscii(source + index, destination + index, length - index, toUpper);
                    }
                    if (index == length)
                    {
                        break;
                    }

                    uint codePoint = GetScalar(s, index, length, out int codePointLength);
                    uint mapped = toUpper ? CharUnicodeInfo.ToUpper(codePoint) : CharUnicodeInfo.ToLower(codePoint);
                    if (codePointLength == 2)
                    {
                        mapped -= 0x10000;
                        destination[index] = (char)(0xD800 + (mapped >> 10));
                        destination[index + 1] = (char)(0xDC00 + (mapped & 0x3FF));
                    }
                    else
                    {
                        destination[index] = (char)mapped;
                    }
                    index += codePointLength;
                }
            }

            return result;
        }

        internal static unsafe int GetHashCodeIgnoreCase(string s)
        {
            string upper = ToUpper(s);
            fixed (char* p = upper)
            {
                return SpanHelpers.ComputeHash(p, upper.Length, Marvin.DefaultSeed);
            }
        }
    }
}
