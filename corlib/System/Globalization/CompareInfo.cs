// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/Globalization/CompareInfo.cs (adapted for IronNet: the corlib runs in
// globalization-invariant mode, where linguistic operations are ordinal and IgnoreCase is ordinal ignore-case).

namespace System.Globalization
{
    public sealed class CompareInfo
    {
        private const CompareOptions ValidIndexMaskOffFlags =
            ~(CompareOptions.IgnoreCase | CompareOptions.IgnoreSymbols | CompareOptions.IgnoreNonSpace |
              CompareOptions.IgnoreWidth | CompareOptions.IgnoreKanaType);

        private const CompareOptions ValidCompareMaskOffFlags =
            ~(CompareOptions.IgnoreCase | CompareOptions.IgnoreSymbols | CompareOptions.IgnoreNonSpace |
              CompareOptions.IgnoreWidth | CompareOptions.IgnoreKanaType | CompareOptions.StringSort |
              CompareOptions.NumericOrdering);

        internal static readonly CompareInfo Invariant = new CompareInfo();

        private CompareInfo()
        {
        }

        public static CompareInfo GetCompareInfo(int culture)
        {
            return CultureInfo.GetCultureInfo(culture).CompareInfo;
        }

        public static CompareInfo GetCompareInfo(string name)
        {
            ArgumentNullException.ThrowIfNull(name);
            return CultureInfo.GetCultureInfo(name).CompareInfo;
        }

        public string Name => string.Empty;

        public int LCID => CultureInfo.LOCALE_INVARIANT;

        public int Compare(string string1, string string2)
        {
            return Compare(string1, string2, CompareOptions.None);
        }

        public int Compare(string string1, string string2, CompareOptions options)
        {
            if (string1 == null || string2 == null)
            {
                CheckCompareOptionsForCompare(options);
                return string1 == null ? (string2 == null ? 0 : -1) : 1;
            }

            return CompareCore(string1, 0, string1.Length, string2, 0, string2.Length, options);
        }

        public int Compare(string string1, int offset1, int length1, string string2, int offset2, int length2)
        {
            return Compare(string1, offset1, length1, string2, offset2, length2, CompareOptions.None);
        }

        public int Compare(string string1, int offset1, string string2, int offset2, CompareOptions options)
        {
            return Compare(string1, offset1, string1 == null ? 0 : string1.Length - offset1,
                           string2, offset2, string2 == null ? 0 : string2.Length - offset2, options);
        }

        public int Compare(string string1, int offset1, string string2, int offset2)
        {
            return Compare(string1, offset1, string2, offset2, CompareOptions.None);
        }

        public int Compare(string string1, int offset1, int length1, string string2, int offset2, int length2, CompareOptions options)
        {
            if (!IsValidRange(string1, offset1, length1) || !IsValidRange(string2, offset2, length2))
            {
                ArgumentOutOfRangeException.ThrowIfNegative(length1);
                ArgumentOutOfRangeException.ThrowIfNegative(length2);
                ArgumentOutOfRangeException.ThrowIfNegative(offset1);
                ArgumentOutOfRangeException.ThrowIfNegative(offset2);
                if (offset1 > (string1 == null ? 0 : string1.Length) - length1)
                {
                    throw new ArgumentOutOfRangeException(nameof(string1), SR.ArgumentOutOfRange_OffsetLength);
                }
                throw new ArgumentOutOfRangeException(nameof(string2), SR.ArgumentOutOfRange_OffsetLength);
            }

            if (string1 == null || string2 == null)
            {
                CheckCompareOptionsForCompare(options);
                return string1 == null ? (string2 == null ? 0 : -1) : 1;
            }

            return CompareCore(string1, offset1, length1, string2, offset2, length2, options);
        }

        // A null string is a valid range only when it is empty at offset 0.
        private static bool IsValidRange(string s, int offset, int length)
        {
            if (s == null)
            {
                return offset == 0 && length == 0;
            }
            return offset >= 0 && length >= 0 && offset <= s.Length - length;
        }

        internal static unsafe int CompareCore(string string1, int offset1, int length1, string string2, int offset2, int length2, CompareOptions options)
        {
            if ((options & ValidCompareMaskOffFlags) != 0 && options != CompareOptions.Ordinal && options != CompareOptions.OrdinalIgnoreCase)
            {
                ThrowCompareOptionsCheckFailed(options);
            }
            if ((object)string1 == string2 && offset1 == offset2 && length1 == length2)
            {
                return 0;
            }
            if ((options & (CompareOptions.IgnoreCase | CompareOptions.OrdinalIgnoreCase)) != 0)
            {
                return Ordinal.CompareIgnoreCase(string1, offset1, length1, string2, offset2, length2);
            }

            fixed (char* first = string1)
            fixed (char* second = string2)
            {
                return SpanHelpers.SequenceCompareTo(first + offset1, length1, second + offset2, length2);
            }
        }

        private static void CheckCompareOptionsForCompare(CompareOptions options)
        {
            if ((options & ValidCompareMaskOffFlags) != 0 && options != CompareOptions.Ordinal && options != CompareOptions.OrdinalIgnoreCase)
            {
                ThrowCompareOptionsCheckFailed(options);
            }
        }

        private static void ThrowCompareOptionsCheckFailed(CompareOptions options)
        {
            throw new ArgumentException(((options & CompareOptions.Ordinal) != 0) ? SR.Argument_CompareOptionOrdinal : SR.Argument_InvalidFlag, nameof(options));
        }

        // Whether the options select a case-insensitive search; throws for an invalid combination ("Value of flags is
        // invalid." as .NET's IndexOf does).
        private static bool IsIgnoreCaseForIndex(CompareOptions options)
        {
            if ((options & ValidIndexMaskOffFlags) == 0)
            {
                return (options & CompareOptions.IgnoreCase) != 0;
            }
            if (options == CompareOptions.Ordinal)
            {
                return false;
            }
            if (options == CompareOptions.OrdinalIgnoreCase)
            {
                return true;
            }
            throw new ArgumentException(SR.Argument_InvalidFlag, nameof(options));
        }

        // The same for IsPrefix and IsSuffix, which report an invalid combination as Compare does.
        private static bool IsIgnoreCaseForMatch(CompareOptions options)
        {
            if ((options & ValidIndexMaskOffFlags) == 0)
            {
                return (options & CompareOptions.IgnoreCase) != 0;
            }
            if (options == CompareOptions.Ordinal)
            {
                return false;
            }
            if (options == CompareOptions.OrdinalIgnoreCase)
            {
                return true;
            }
            ThrowCompareOptionsCheckFailed(options);
            return false;
        }

        public bool IsPrefix(string source, string prefix, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(prefix);

            // The empty string is a prefix of every string, whatever the options (.NET checks them after this).
            if (prefix.Length == 0)
            {
                return true;
            }

            bool ignoreCase = IsIgnoreCaseForMatch(options);
            if (prefix.Length > source.Length)
            {
                return false;
            }
            return ignoreCase
                ? Ordinal.EqualsIgnoreCase(source, 0, prefix, 0, prefix.Length)
                : string.CompareOrdinal(source, 0, prefix, 0, prefix.Length) == 0;
        }

        public bool IsPrefix(string source, string prefix)
        {
            return IsPrefix(source, prefix, CompareOptions.None);
        }

        public bool IsSuffix(string source, string suffix, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(suffix);

            if (suffix.Length == 0)
            {
                return true;
            }

            bool ignoreCase = IsIgnoreCaseForMatch(options);
            int offset = source.Length - suffix.Length;
            if (offset < 0)
            {
                return false;
            }
            return ignoreCase
                ? Ordinal.EqualsIgnoreCase(source, offset, suffix, 0, suffix.Length)
                : string.CompareOrdinal(source, offset, suffix, 0, suffix.Length) == 0;
        }

        public bool IsSuffix(string source, string suffix)
        {
            return IsSuffix(source, suffix, CompareOptions.None);
        }

        public int IndexOf(string source, char value)
        {
            return IndexOf(source, value, CompareOptions.None);
        }

        public int IndexOf(string source, char value, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            return IndexOf(source, value, 0, source.Length, options);
        }

        public int IndexOf(string source, char value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(source);
            return IndexOf(source, value, startIndex, source.Length - startIndex, CompareOptions.None);
        }

        public int IndexOf(string source, char value, int startIndex, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            return IndexOf(source, value, startIndex, source.Length - startIndex, options);
        }

        public int IndexOf(string source, char value, int startIndex, int count)
        {
            return IndexOf(source, value, startIndex, count, CompareOptions.None);
        }

        public int IndexOf(string source, char value, int startIndex, int count, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            CheckIndexRange(source, startIndex, count);
            return IndexOfCore(source, startIndex, count, value.ToString(), options);
        }

        public int IndexOf(string source, string value)
        {
            return IndexOf(source, value, CompareOptions.None);
        }

        public int IndexOf(string source, string value, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(value);
            return IndexOfCore(source, 0, source.Length, value, options);
        }

        public int IndexOf(string source, string value, int startIndex)
        {
            ArgumentNullException.ThrowIfNull(source);
            return IndexOf(source, value, startIndex, source.Length - startIndex, CompareOptions.None);
        }

        public int IndexOf(string source, string value, int startIndex, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            return IndexOf(source, value, startIndex, source.Length - startIndex, options);
        }

        public int IndexOf(string source, string value, int startIndex, int count)
        {
            return IndexOf(source, value, startIndex, count, CompareOptions.None);
        }

        public int IndexOf(string source, string value, int startIndex, int count, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(value);
            CheckIndexRange(source, startIndex, count);
            return IndexOfCore(source, startIndex, count, value, options);
        }

        private static void CheckIndexRange(string source, int startIndex, int count)
        {
            if (startIndex < 0 || count < 0 || startIndex > source.Length - count)
            {
                if ((uint)startIndex > (uint)source.Length)
                {
                    throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
                }
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_Count);
            }
        }

        // The first match of value in source[startIndex, startIndex + count), as an index into source; an empty value
        // matches at startIndex.
        internal static unsafe int IndexOfCore(string source, int startIndex, int count, string value, CompareOptions options)
        {
            if (IsIgnoreCaseForIndex(options))
            {
                if (value.Length == 0)
                {
                    return startIndex;
                }
                return value.Length > count ? -1 : Ordinal.IndexOfIgnoreCase(source, startIndex, count, value);
            }

            fixed (char* searchSpace = source)
            fixed (char* valueChars = value)
            {
                int index = SpanHelpers.IndexOfSequence(searchSpace + startIndex, count, valueChars, value.Length);
                return index < 0 ? -1 : index + startIndex;
            }
        }

        public int LastIndexOf(string source, char value)
        {
            return LastIndexOf(source, value, CompareOptions.None);
        }

        public int LastIndexOf(string source, char value, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            return LastIndexOf(source, value, source.Length - 1, source.Length, options);
        }

        public int LastIndexOf(string source, char value, int startIndex)
        {
            return LastIndexOf(source, value, startIndex, startIndex + 1, CompareOptions.None);
        }

        public int LastIndexOf(string source, char value, int startIndex, CompareOptions options)
        {
            return LastIndexOf(source, value, startIndex, startIndex + 1, options);
        }

        public int LastIndexOf(string source, char value, int startIndex, int count)
        {
            return LastIndexOf(source, value, startIndex, count, CompareOptions.None);
        }

        public int LastIndexOf(string source, char value, int startIndex, int count, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            return LastIndexOfChecked(source, value.ToString(), startIndex, count, options);
        }

        public int LastIndexOf(string source, string value)
        {
            return LastIndexOf(source, value, CompareOptions.None);
        }

        public int LastIndexOf(string source, string value, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(value);
            return LastIndexOfCore(source, 0, source.Length, value, options);
        }

        public int LastIndexOf(string source, string value, int startIndex)
        {
            return LastIndexOf(source, value, startIndex, startIndex + 1, CompareOptions.None);
        }

        public int LastIndexOf(string source, string value, int startIndex, CompareOptions options)
        {
            return LastIndexOf(source, value, startIndex, startIndex + 1, options);
        }

        public int LastIndexOf(string source, string value, int startIndex, int count)
        {
            return LastIndexOf(source, value, startIndex, count, CompareOptions.None);
        }

        public int LastIndexOf(string source, string value, int startIndex, int count, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);
            ArgumentNullException.ThrowIfNull(value);
            return LastIndexOfChecked(source, value, startIndex, count, options);
        }

        // startIndex is the last code unit searched and count the number of code units searched; the historical
        // startIndex == Length (and -1 on an empty source) are accepted and normalized.
        private static int LastIndexOfChecked(string source, string value, int startIndex, int count, CompareOptions options)
        {
            if ((uint)startIndex >= (uint)source.Length)
            {
                if (startIndex == -1 && source.Length == 0)
                {
                    count = 0;
                }
                else if (startIndex == source.Length)
                {
                    startIndex--;
                    if (count > 0)
                    {
                        count--;
                    }
                    return LastIndexOfChecked(source, value, startIndex, count, options);
                }
                else
                {
                    throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLess);
                }
            }

            startIndex = startIndex - count + 1;
            if (startIndex < 0 || count < 0 || startIndex > source.Length - count)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_Count);
            }

            return LastIndexOfCore(source, startIndex, count, value, options);
        }

        // The last match of value lying in source[startIndex, startIndex + count), as an index into source; an empty
        // value matches at startIndex + count.
        internal static unsafe int LastIndexOfCore(string source, int startIndex, int count, string value, CompareOptions options)
        {
            if (IsIgnoreCaseForIndex(options))
            {
                if (value.Length == 0)
                {
                    return startIndex + count;
                }
                return value.Length > count ? -1 : Ordinal.LastIndexOfIgnoreCase(source, startIndex, count, value);
            }

            fixed (char* searchSpace = source)
            fixed (char* valueChars = value)
            {
                int index = SpanHelpers.LastIndexOfSequence(searchSpace + startIndex, count, valueChars, value.Length);
                return index < 0 ? -1 : index + startIndex;
            }
        }

        public int GetHashCode(string source, CompareOptions options)
        {
            ArgumentNullException.ThrowIfNull(source);

            if ((options & ValidCompareMaskOffFlags) == 0)
            {
                return (options & CompareOptions.IgnoreCase) != 0 ? Ordinal.GetHashCodeIgnoreCase(source) : source.GetHashCode();
            }
            if (options == CompareOptions.Ordinal)
            {
                return source.GetHashCode();
            }
            if (options == CompareOptions.OrdinalIgnoreCase)
            {
                return Ordinal.GetHashCodeIgnoreCase(source);
            }
            ThrowCompareOptionsCheckFailed(options);
            return -1;
        }

        public override bool Equals(object value)
        {
            return value is CompareInfo;
        }

        public override int GetHashCode()
        {
            return Name.GetHashCode();
        }

        public override string ToString()
        {
            return "CompareInfo - " + Name;
        }
    }
}
