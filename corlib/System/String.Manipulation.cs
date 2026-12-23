// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0,
// src/libraries/System.Private.CoreLib/src/System/String.Manipulation.cs (adapted for IronNet: no spans; strings are
// built with FastAllocateString and SpanHelpers copies, and composite formatting with StringBuilder).

using System.Collections.Generic;
using System.Globalization;
using System.Text;

namespace System
{
    public sealed partial class String
    {
        // Copies src into dest at destPos; the caller guarantees the room.
        private static unsafe void FillStringChecked(string dest, int destPos, string src)
        {
            if (src.Length == 0)
            {
                return;
            }

            fixed (char* destination = dest)
            fixed (char* source = src)
            {
                SpanHelpers.CopyChars(destination + destPos, source, src.Length);
            }
        }

        // A new string of the code units of source[startIndex, startIndex + length).
        private static unsafe string CopySubstring(string source, int startIndex, int length)
        {
            string result = FastAllocateString(length);
            fixed (char* destination = result)
            fixed (char* chars = source)
            {
                SpanHelpers.CopyChars(destination, chars + startIndex, length);
            }
            return result;
        }

        public static string Concat(object arg0)
        {
            return arg0?.ToString() ?? Empty;
        }

        public static string Concat(object arg0, object arg1)
        {
            return Concat(arg0?.ToString(), arg1?.ToString());
        }

        public static string Concat(object arg0, object arg1, object arg2)
        {
            return Concat(arg0?.ToString(), arg1?.ToString(), arg2?.ToString());
        }

        public static string Concat(params object[] args)
        {
            ArgumentNullException.ThrowIfNull(args);

            if (args.Length <= 1)
            {
                return args.Length == 0 ? Empty : args[0]?.ToString() ?? Empty;
            }

            string[] strings = new string[args.Length];
            for (int i = 0; i < args.Length; i++)
            {
                strings[i] = args[i]?.ToString() ?? Empty;
            }
            return ConcatStrings(strings);
        }

        public static string Concat<T>(IEnumerable<T> values)
        {
            ArgumentNullException.ThrowIfNull(values);

            StringBuilder result = new StringBuilder();
            foreach (T value in values)
            {
                if (value != null)
                {
                    result.Append(value.ToString());
                }
            }
            return result.ToString();
        }

        public static string Concat(IEnumerable<string> values)
        {
            ArgumentNullException.ThrowIfNull(values);

            StringBuilder result = new StringBuilder();
            foreach (string value in values)
            {
                result.Append(value);
            }
            return result.ToString();
        }

        public static string Concat(string str0, string str1)
        {
            if (IsNullOrEmpty(str0))
            {
                return IsNullOrEmpty(str1) ? Empty : str1;
            }

            if (IsNullOrEmpty(str1))
            {
                return str0;
            }

            int str0Length = str0.Length;
            string result = FastAllocateString(checked(str0Length + str1.Length));
            FillStringChecked(result, 0, str0);
            FillStringChecked(result, str0Length, str1);
            return result;
        }

        public static string Concat(string str0, string str1, string str2)
        {
            if (IsNullOrEmpty(str0))
            {
                return Concat(str1, str2);
            }

            if (IsNullOrEmpty(str1))
            {
                return Concat(str0, str2);
            }

            if (IsNullOrEmpty(str2))
            {
                return Concat(str0, str1);
            }

            int totalLength = checked(str0.Length + str1.Length + str2.Length);
            string result = FastAllocateString(totalLength);
            FillStringChecked(result, 0, str0);
            FillStringChecked(result, str0.Length, str1);
            FillStringChecked(result, str0.Length + str1.Length, str2);
            return result;
        }

        public static string Concat(string str0, string str1, string str2, string str3)
        {
            if (IsNullOrEmpty(str0))
            {
                return Concat(str1, str2, str3);
            }

            if (IsNullOrEmpty(str1))
            {
                return Concat(str0, str2, str3);
            }

            if (IsNullOrEmpty(str2))
            {
                return Concat(str0, str1, str3);
            }

            if (IsNullOrEmpty(str3))
            {
                return Concat(str0, str1, str2);
            }

            int totalLength = checked(str0.Length + str1.Length + str2.Length + str3.Length);
            string result = FastAllocateString(totalLength);
            FillStringChecked(result, 0, str0);
            FillStringChecked(result, str0.Length, str1);
            FillStringChecked(result, str0.Length + str1.Length, str2);
            FillStringChecked(result, str0.Length + str1.Length + str2.Length, str3);
            return result;
        }

        public static string Concat(params string[] values)
        {
            ArgumentNullException.ThrowIfNull(values);

            if (values.Length <= 1)
            {
                return values.Length == 0 ? Empty : values[0] ?? Empty;
            }

            return ConcatStrings(values);
        }

        // One allocation for the whole result; null entries count as empty.
        private static string ConcatStrings(string[] values)
        {
            long totalLengthLong = 0;
            for (int i = 0; i < values.Length; i++)
            {
                string value = values[i];
                if (value != null)
                {
                    totalLengthLong += value.Length;
                }
            }

            if (totalLengthLong > int.MaxValue)
            {
                throw new OutOfMemoryException();
            }

            int totalLength = (int)totalLengthLong;
            if (totalLength == 0)
            {
                return Empty;
            }

            string result = FastAllocateString(totalLength);
            int copiedLength = 0;
            for (int i = 0; i < values.Length; i++)
            {
                string value = values[i];
                if (!IsNullOrEmpty(value))
                {
                    FillStringChecked(result, copiedLength, value);
                    copiedLength += value.Length;
                }
            }

            return result;
        }

        public static string Format(string format, object arg0)
        {
            return FormatHelper(null, format, new object[] { arg0 });
        }

        public static string Format(string format, object arg0, object arg1)
        {
            return FormatHelper(null, format, new object[] { arg0, arg1 });
        }

        public static string Format(string format, object arg0, object arg1, object arg2)
        {
            return FormatHelper(null, format, new object[] { arg0, arg1, arg2 });
        }

        public static string Format(string format, params object[] args)
        {
            if (args is null)
            {
                throw new ArgumentNullException(format is null ? nameof(format) : nameof(args));
            }

            return FormatHelper(null, format, args);
        }

        public static string Format(IFormatProvider provider, string format, object arg0)
        {
            return FormatHelper(provider, format, new object[] { arg0 });
        }

        public static string Format(IFormatProvider provider, string format, object arg0, object arg1)
        {
            return FormatHelper(provider, format, new object[] { arg0, arg1 });
        }

        public static string Format(IFormatProvider provider, string format, object arg0, object arg1, object arg2)
        {
            return FormatHelper(provider, format, new object[] { arg0, arg1, arg2 });
        }

        public static string Format(IFormatProvider provider, string format, params object[] args)
        {
            if (args is null)
            {
                throw new ArgumentNullException(format is null ? nameof(format) : nameof(args));
            }

            return FormatHelper(provider, format, args);
        }

        private static string FormatHelper(IFormatProvider provider, string format, object[] args)
        {
            ArgumentNullException.ThrowIfNull(format);

            StringBuilder builder = new StringBuilder(format.Length + args.Length * 8);
            builder.AppendFormatHelper(provider, format, args);
            return builder.ToString();
        }

        public string Insert(int startIndex, string value)
        {
            ArgumentNullException.ThrowIfNull(value);
            ArgumentOutOfRangeException.ThrowIfGreaterThan((uint)startIndex, (uint)Length, nameof(startIndex));

            int oldLength = Length;
            int insertLength = value.Length;

            if (oldLength == 0)
            {
                return value;
            }
            if (insertLength == 0)
            {
                return this;
            }

            string result = FastAllocateString(oldLength + insertLength);
            unsafe
            {
                fixed (char* destination = result)
                fixed (char* source = this)
                fixed (char* inserted = value)
                {
                    SpanHelpers.CopyChars(destination, source, startIndex);
                    SpanHelpers.CopyChars(destination + startIndex, inserted, insertLength);
                    SpanHelpers.CopyChars(destination + startIndex + insertLength, source + startIndex, oldLength - startIndex);
                }
            }
            return result;
        }

        public static string Join(char separator, params string[] value)
        {
            ArgumentNullException.ThrowIfNull(value);
            return JoinCore(new string(separator, 1), value, 0, value.Length);
        }

        public static string Join(string separator, params string[] value)
        {
            ArgumentNullException.ThrowIfNull(value);
            return JoinCore(separator, value, 0, value.Length);
        }

        public static string Join(char separator, string[] value, int startIndex, int count)
        {
            return JoinCore(new string(separator, 1), value, startIndex, count);
        }

        public static string Join(string separator, string[] value, int startIndex, int count)
        {
            return JoinCore(separator, value, startIndex, count);
        }

        private static string JoinCore(string separator, string[] value, int startIndex, int count)
        {
            ArgumentNullException.ThrowIfNull(value);
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            if (startIndex > value.Length - count)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexCountBuffer);
            }

            if (count <= 1)
            {
                return count == 0 ? Empty : value[startIndex] ?? Empty;
            }

            separator = separator ?? Empty;
            string[] parts = new string[count * 2 - 1];
            for (int i = 0; i < count; i++)
            {
                if (i > 0)
                {
                    parts[i * 2 - 1] = separator;
                }
                parts[i * 2] = value[startIndex + i];
            }
            return ConcatStrings(parts);
        }

        public static string Join(string separator, IEnumerable<string> values)
        {
            ArgumentNullException.ThrowIfNull(values);

            using (IEnumerator<string> en = values.GetEnumerator())
            {
                if (!en.MoveNext())
                {
                    return Empty;
                }

                string firstValue = en.Current;
                if (!en.MoveNext())
                {
                    return firstValue ?? Empty;
                }

                StringBuilder result = new StringBuilder();
                result.Append(firstValue);
                do
                {
                    result.Append(separator);
                    result.Append(en.Current);
                }
                while (en.MoveNext());

                return result.ToString();
            }
        }

        public static string Join(char separator, params object[] values)
        {
            ArgumentNullException.ThrowIfNull(values);
            return JoinCore(new string(separator, 1), values);
        }

        public static string Join(string separator, params object[] values)
        {
            ArgumentNullException.ThrowIfNull(values);
            return JoinCore(separator, values);
        }

        private static string JoinCore(string separator, object[] values)
        {
            if (values.Length == 0)
            {
                return Empty;
            }

            string firstString = values[0]?.ToString();
            if (values.Length == 1)
            {
                return firstString ?? Empty;
            }

            StringBuilder result = new StringBuilder();
            result.Append(firstString);
            for (int i = 1; i < values.Length; i++)
            {
                result.Append(separator);
                object value = values[i];
                if (value != null)
                {
                    result.Append(value.ToString());
                }
            }

            return result.ToString();
        }

        public static string Join<T>(char separator, IEnumerable<T> values)
        {
            return JoinCore(new string(separator, 1), values);
        }

        public static string Join<T>(string separator, IEnumerable<T> values)
        {
            return JoinCore(separator, values);
        }

        private static string JoinCore<T>(string separator, IEnumerable<T> values)
        {
            ArgumentNullException.ThrowIfNull(values);

            using (IEnumerator<T> en = values.GetEnumerator())
            {
                if (!en.MoveNext())
                {
                    return Empty;
                }

                T currentValue = en.Current;
                string firstString = currentValue?.ToString();
                if (!en.MoveNext())
                {
                    return firstString ?? Empty;
                }

                StringBuilder result = new StringBuilder();
                result.Append(firstString);
                do
                {
                    currentValue = en.Current;
                    result.Append(separator);
                    if (currentValue != null)
                    {
                        result.Append(currentValue.ToString());
                    }
                }
                while (en.MoveNext());

                return result.ToString();
            }
        }

        public string PadLeft(int totalWidth)
        {
            return PadLeft(totalWidth, ' ');
        }

        public unsafe string PadLeft(int totalWidth, char paddingChar)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(totalWidth);
            int oldLength = Length;
            int count = totalWidth - oldLength;
            if (count <= 0)
            {
                return this;
            }

            string result = FastAllocateString(totalWidth);
            fixed (char* destination = result)
            fixed (char* source = this)
            {
                SpanHelpers.Fill(destination, paddingChar, count);
                SpanHelpers.CopyChars(destination + count, source, oldLength);
            }
            return result;
        }

        public string PadRight(int totalWidth)
        {
            return PadRight(totalWidth, ' ');
        }

        public unsafe string PadRight(int totalWidth, char paddingChar)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(totalWidth);
            int oldLength = Length;
            int count = totalWidth - oldLength;
            if (count <= 0)
            {
                return this;
            }

            string result = FastAllocateString(totalWidth);
            fixed (char* destination = result)
            fixed (char* source = this)
            {
                SpanHelpers.CopyChars(destination, source, oldLength);
                SpanHelpers.Fill(destination + oldLength, paddingChar, count);
            }
            return result;
        }

        public unsafe string Remove(int startIndex, int count)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            int oldLength = Length;
            ArgumentOutOfRangeException.ThrowIfGreaterThan(count, oldLength - startIndex);

            if (count == 0)
            {
                return this;
            }
            int newLength = oldLength - count;
            if (newLength == 0)
            {
                return Empty;
            }

            string result = FastAllocateString(newLength);
            fixed (char* destination = result)
            fixed (char* source = this)
            {
                SpanHelpers.CopyChars(destination, source, startIndex);
                SpanHelpers.CopyChars(destination + startIndex, source + startIndex + count, newLength - startIndex);
            }
            return result;
        }

        public string Remove(int startIndex)
        {
            if ((uint)startIndex > Length)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), startIndex < 0 ? SR.ArgumentOutOfRange_StartIndex : SR.ArgumentOutOfRange_StartIndexLargerThanLength);
            }

            return Substring(0, startIndex);
        }

        public string Replace(string oldValue, string newValue, bool ignoreCase, CultureInfo culture)
        {
            return ReplaceCore(oldValue, newValue, culture?.CompareInfo, ignoreCase ? CompareOptions.IgnoreCase : CompareOptions.None);
        }

        public string Replace(string oldValue, string newValue, StringComparison comparisonType)
        {
            switch (comparisonType)
            {
                case StringComparison.CurrentCulture:
                case StringComparison.CurrentCultureIgnoreCase:
                    return ReplaceCore(oldValue, newValue, CultureInfo.CurrentCulture.CompareInfo, GetCaseCompareOfComparisonCulture(comparisonType));

                case StringComparison.InvariantCulture:
                case StringComparison.InvariantCultureIgnoreCase:
                    return ReplaceCore(oldValue, newValue, CompareInfo.Invariant, GetCaseCompareOfComparisonCulture(comparisonType));

                case StringComparison.Ordinal:
                    return Replace(oldValue, newValue);

                case StringComparison.OrdinalIgnoreCase:
                    return ReplaceCore(oldValue, newValue, CompareInfo.Invariant, CompareOptions.OrdinalIgnoreCase);

                default:
                    throw new ArgumentException(SR.NotSupported_StringComparison, nameof(comparisonType));
            }
        }

        private string ReplaceCore(string oldValue, string newValue, CompareInfo ci, CompareOptions options)
        {
            ArgumentException.ThrowIfNullOrEmpty(oldValue);

            CompareInfo compareInfo = ci ?? CultureInfo.CurrentCulture.CompareInfo;
            StringBuilder result = null;
            int position = 0;
            while (position <= Length)
            {
                int index = CompareInfo.IndexOfCore(this, position, Length - position, oldValue, options);
                if (index < 0)
                {
                    break;
                }

                result = result ?? new StringBuilder(Length);
                result.Append(this, position, index - position);
                result.Append(newValue);
                position = index + oldValue.Length;
            }

            if (result == null)
            {
                return this;
            }

            result.Append(this, position, Length - position);
            return result.ToString();
        }

        public unsafe string Replace(char oldChar, char newChar)
        {
            if (oldChar == newChar)
            {
                return this;
            }

            int firstIndex = IndexOf(oldChar);
            if (firstIndex < 0)
            {
                return this;
            }

            string result = Copy(this);
            fixed (char* p = result)
            {
                int index = firstIndex;
                while (index >= 0)
                {
                    p[index] = newChar;
                    int next = SpanHelpers.IndexOfChar(p + index + 1, oldChar, result.Length - index - 1);
                    index = next < 0 ? -1 : index + 1 + next;
                }
            }
            return result;
        }

        public unsafe string Replace(string oldValue, string newValue)
        {
            ArgumentException.ThrowIfNullOrEmpty(oldValue);

            newValue = newValue ?? Empty;
            List<int> matches = null;
            fixed (char* source = this)
            fixed (char* old = oldValue)
            {
                int position = 0;
                while (position <= Length - oldValue.Length)
                {
                    int index = SpanHelpers.IndexOfSequence(source + position, Length - position, old, oldValue.Length);
                    if (index < 0)
                    {
                        break;
                    }

                    matches = matches ?? new List<int>();
                    matches.Add(position + index);
                    position += index + oldValue.Length;
                }
            }

            if (matches == null)
            {
                return this;
            }

            long newLength = Length + ((long)newValue.Length - oldValue.Length) * matches.Count;
            if (newLength > int.MaxValue)
            {
                throw new OutOfMemoryException();
            }
            if (newLength == 0)
            {
                return Empty;
            }

            string result = FastAllocateString((int)newLength);
            fixed (char* destination = result)
            fixed (char* source = this)
            fixed (char* replacement = newValue)
            {
                int sourceIndex = 0;
                int destinationIndex = 0;
                for (int i = 0; i < matches.Count; i++)
                {
                    int match = matches[i];
                    int count = match - sourceIndex;
                    SpanHelpers.CopyChars(destination + destinationIndex, source + sourceIndex, count);
                    destinationIndex += count;
                    SpanHelpers.CopyChars(destination + destinationIndex, replacement, newValue.Length);
                    destinationIndex += newValue.Length;
                    sourceIndex = match + oldValue.Length;
                }
                SpanHelpers.CopyChars(destination + destinationIndex, source + sourceIndex, Length - sourceIndex);
            }
            return result;
        }

        public string[] Split(char separator, StringSplitOptions options = StringSplitOptions.None)
        {
            return SplitInternal(new char[] { separator }, int.MaxValue, options);
        }

        public string[] Split(char separator, int count, StringSplitOptions options = StringSplitOptions.None)
        {
            return SplitInternal(new char[] { separator }, count, options);
        }

        public string[] Split(params char[] separator)
        {
            return SplitInternal(separator, int.MaxValue, StringSplitOptions.None);
        }

        public string[] Split(char[] separator, int count)
        {
            return SplitInternal(separator, count, StringSplitOptions.None);
        }

        public string[] Split(char[] separator, StringSplitOptions options)
        {
            return SplitInternal(separator, int.MaxValue, options);
        }

        public string[] Split(char[] separator, int count, StringSplitOptions options)
        {
            return SplitInternal(separator, count, options);
        }

        public string[] Split(string separator, StringSplitOptions options = StringSplitOptions.None)
        {
            return SplitInternal(separator ?? Empty, null, int.MaxValue, options);
        }

        public string[] Split(string separator, int count, StringSplitOptions options = StringSplitOptions.None)
        {
            return SplitInternal(separator ?? Empty, null, count, options);
        }

        public string[] Split(string[] separator, StringSplitOptions options)
        {
            return SplitInternal(null, separator, int.MaxValue, options);
        }

        public string[] Split(string[] separator, int count, StringSplitOptions options)
        {
            return SplitInternal(null, separator, count, options);
        }

        // An empty or null separator set splits at white space.
        private unsafe string[] SplitInternal(char[] separators, int count, StringSplitOptions options)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            CheckStringSplitOptions(options);

            if (count <= 1 || Length == 0)
            {
                return CreateSplitArrayOfThisAsSoleValue(options, count);
            }

            bool splitOnWhiteSpace = separators == null || separators.Length == 0;
            if (splitOnWhiteSpace && count > Length)
            {
                options &= ~StringSplitOptions.TrimEntries;
            }

            List<int> sepList = new List<int>();
            if (splitOnWhiteSpace)
            {
                for (int i = 0; i < Length; i++)
                {
                    if (char.IsWhiteSpace(this[i]))
                    {
                        sepList.Add(i);
                    }
                }
            }
            else
            {
                fixed (char* source = this)
                fixed (char* values = separators)
                {
                    int position = 0;
                    while (position < Length)
                    {
                        int index = SpanHelpers.IndexOfAnyChar(source + position, Length - position, values, separators.Length);
                        if (index < 0)
                        {
                            break;
                        }

                        sepList.Add(position + index);
                        position += index + 1;
                    }
                }
            }

            if (sepList.Count == 0)
            {
                return CreateSplitArrayOfThisAsSoleValue(options, 1);
            }

            return options != StringSplitOptions.None
                ? SplitWithPostProcessing(sepList, null, 1, count, options)
                : SplitWithoutPostProcessing(sepList, null, 1, count);
        }

        private unsafe string[] SplitInternal(string separator, string[] separators, int count, StringSplitOptions options)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            CheckStringSplitOptions(options);

            bool singleSeparator = separator != null;

            if (!singleSeparator && (separators == null || separators.Length == 0))
            {
                return SplitInternal((char[])null, count, options);
            }

            if (count <= 1 || Length == 0 || (singleSeparator && separator.Length == 0))
            {
                return CreateSplitArrayOfThisAsSoleValue(options, count <= 1 ? count : 1);
            }

            List<int> sepList = new List<int>();
            List<int> lengthList = null;
            if (singleSeparator)
            {
                fixed (char* source = this)
                fixed (char* sep = separator)
                {
                    int position = 0;
                    while (position < Length)
                    {
                        int index = SpanHelpers.IndexOfSequence(source + position, Length - position, sep, separator.Length);
                        if (index < 0)
                        {
                            break;
                        }

                        sepList.Add(position + index);
                        position += index + separator.Length;
                    }
                }
            }
            else
            {
                lengthList = new List<int>();
                for (int i = 0; i < Length; i++)
                {
                    for (int j = 0; j < separators.Length; j++)
                    {
                        string candidate = separators[j];
                        if (IsNullOrEmpty(candidate))
                        {
                            continue;
                        }

                        int currentSepLength = candidate.Length;
                        if (this[i] == candidate[0] && currentSepLength <= Length - i &&
                            (currentSepLength == 1 || CompareOrdinalHelper(this, i, currentSepLength, candidate, 0, currentSepLength) == 0))
                        {
                            sepList.Add(i);
                            lengthList.Add(currentSepLength);
                            i += currentSepLength - 1;
                            break;
                        }
                    }
                }
            }

            if (sepList.Count == 0)
            {
                return CreateSplitArrayOfThisAsSoleValue(options, count);
            }

            int defaultLength = singleSeparator ? separator.Length : 0;
            return options != StringSplitOptions.None
                ? SplitWithPostProcessing(sepList, lengthList, defaultLength, count, options)
                : SplitWithoutPostProcessing(sepList, lengthList, defaultLength, count);
        }

        private string[] CreateSplitArrayOfThisAsSoleValue(StringSplitOptions options, int count)
        {
            if (count != 0)
            {
                string candidate = this;

                if ((options & StringSplitOptions.TrimEntries) != 0)
                {
                    candidate = candidate.Trim();
                }

                if ((options & StringSplitOptions.RemoveEmptyEntries) == 0 || candidate.Length != 0)
                {
                    return new string[] { candidate };
                }
            }

            return Array.Empty<string>();
        }

        private string[] SplitWithoutPostProcessing(List<int> sepList, List<int> lengthList, int defaultLength, int count)
        {
            int currIndex = 0;
            int arrIndex = 0;

            count--;
            int numActualReplaces = (sepList.Count < count) ? sepList.Count : count;

            string[] splitStrings = new string[numActualReplaces + 1];

            for (int i = 0; i < numActualReplaces && currIndex < Length; i++)
            {
                splitStrings[arrIndex++] = Substring(currIndex, sepList[i] - currIndex);
                currIndex = sepList[i] + (lengthList == null ? defaultLength : lengthList[i]);
            }

            if (currIndex < Length && numActualReplaces >= 0)
            {
                splitStrings[arrIndex] = Substring(currIndex);
            }
            else if (arrIndex == numActualReplaces)
            {
                splitStrings[arrIndex] = Empty;
            }

            return splitStrings;
        }

        // The entry source[start, start + length), trimmed of white space when the options say so.
        private string SplitEntry(int start, int length, StringSplitOptions options)
        {
            if ((options & StringSplitOptions.TrimEntries) != 0)
            {
                while (length > 0 && char.IsWhiteSpace(this[start]))
                {
                    start++;
                    length--;
                }
                while (length > 0 && char.IsWhiteSpace(this[start + length - 1]))
                {
                    length--;
                }
            }

            return Substring(start, length);
        }

        private string[] SplitWithPostProcessing(List<int> sepList, List<int> lengthList, int defaultLength, int count, StringSplitOptions options)
        {
            int numReplaces = sepList.Count;
            int maxItems = (numReplaces < count) ? (numReplaces + 1) : count;
            string[] splitStrings = new string[maxItems];

            int currIndex = 0;
            int arrIndex = 0;
            string thisEntry;

            for (int i = 0; i < numReplaces; i++)
            {
                thisEntry = SplitEntry(currIndex, sepList[i] - currIndex, options);
                if (thisEntry.Length != 0 || (options & StringSplitOptions.RemoveEmptyEntries) == 0)
                {
                    splitStrings[arrIndex++] = thisEntry;
                }
                currIndex = sepList[i] + (lengthList == null ? defaultLength : lengthList[i]);
                if (arrIndex == count - 1)
                {
                    if ((options & StringSplitOptions.RemoveEmptyEntries) != 0)
                    {
                        while (++i < numReplaces)
                        {
                            thisEntry = SplitEntry(currIndex, sepList[i] - currIndex, options);
                            if (thisEntry.Length != 0)
                            {
                                break;
                            }
                            currIndex = sepList[i] + (lengthList == null ? defaultLength : lengthList[i]);
                        }
                    }
                    break;
                }
            }

            thisEntry = SplitEntry(currIndex, Length - currIndex, options);
            if (thisEntry.Length != 0 || (options & StringSplitOptions.RemoveEmptyEntries) == 0)
            {
                splitStrings[arrIndex++] = thisEntry;
            }

            if (arrIndex != splitStrings.Length)
            {
                string[] trimmed = new string[arrIndex];
                Array.Copy(splitStrings, trimmed, arrIndex);
                splitStrings = trimmed;
            }
            return splitStrings;
        }

        internal static void CheckStringSplitOptions(StringSplitOptions options)
        {
            const StringSplitOptions AllValidFlags = StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries;

            if ((options & ~AllValidFlags) != 0)
            {
                throw new ArgumentException(SR.Argument_InvalidFlag, nameof(options));
            }
        }

        public string Substring(int startIndex)
        {
            if (startIndex == 0)
            {
                return this;
            }

            int length = Length - startIndex;
            if (length == 0)
            {
                return Empty;
            }

            if ((uint)startIndex > (uint)Length)
            {
                ThrowSubstringArgumentOutOfRange(startIndex, length);
            }

            return CopySubstring(this, startIndex, length);
        }

        public string Substring(int startIndex, int length)
        {
            if ((uint)startIndex > (uint)Length || (uint)length > (uint)(Length - startIndex))
            {
                ThrowSubstringArgumentOutOfRange(startIndex, length);
            }

            if (length == 0)
            {
                return Empty;
            }

            if (length == Length)
            {
                return this;
            }

            return CopySubstring(this, startIndex, length);
        }

        private void ThrowSubstringArgumentOutOfRange(int startIndex, int length)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);

            if (startIndex > Length)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_StartIndexLargerThanLength);
            }

            ArgumentOutOfRangeException.ThrowIfNegative(length);

            throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_IndexLength);
        }

        public string ToLower()
        {
            return ToLower(null);
        }

        public string ToLower(CultureInfo culture)
        {
            CultureInfo cult = culture ?? CultureInfo.CurrentCulture;
            return cult.TextInfo.ToLower(this);
        }

        public string ToLowerInvariant()
        {
            return TextInfo.Invariant.ToLower(this);
        }

        public string ToUpper()
        {
            return ToUpper(null);
        }

        public string ToUpper(CultureInfo culture)
        {
            CultureInfo cult = culture ?? CultureInfo.CurrentCulture;
            return cult.TextInfo.ToUpper(this);
        }

        public string ToUpperInvariant()
        {
            return TextInfo.Invariant.ToUpper(this);
        }

        public string Trim()
        {
            return TrimHelper(null, TrimBoth);
        }

        public string Trim(char trimChar)
        {
            return TrimHelper(new char[] { trimChar }, TrimBoth);
        }

        public string Trim(params char[] trimChars)
        {
            return TrimHelper(trimChars, TrimBoth);
        }

        public string TrimStart()
        {
            return TrimHelper(null, TrimHead);
        }

        public string TrimStart(char trimChar)
        {
            return TrimHelper(new char[] { trimChar }, TrimHead);
        }

        public string TrimStart(params char[] trimChars)
        {
            return TrimHelper(trimChars, TrimHead);
        }

        public string TrimEnd()
        {
            return TrimHelper(null, TrimTail);
        }

        public string TrimEnd(char trimChar)
        {
            return TrimHelper(new char[] { trimChar }, TrimTail);
        }

        public string TrimEnd(params char[] trimChars)
        {
            return TrimHelper(trimChars, TrimTail);
        }

        private const int TrimHead = 0;
        private const int TrimTail = 1;
        private const int TrimBoth = 2;

        // A null or empty trimChars trims white space.
        private string TrimHelper(char[] trimChars, int trimType)
        {
            bool whiteSpace = trimChars == null || trimChars.Length == 0;
            int end = Length - 1;
            int start = 0;

            if (trimType != TrimTail)
            {
                for (start = 0; start < Length; start++)
                {
                    char ch = this[start];
                    if (whiteSpace ? !char.IsWhiteSpace(ch) : Array.IndexOf(trimChars, ch) < 0)
                    {
                        break;
                    }
                }
            }

            if (trimType != TrimHead)
            {
                for (end = Length - 1; end >= start; end--)
                {
                    char ch = this[end];
                    if (whiteSpace ? !char.IsWhiteSpace(ch) : Array.IndexOf(trimChars, ch) < 0)
                    {
                        break;
                    }
                }
            }

            int len = end - start + 1;
            return len == Length ? this : (len == 0 ? Empty : CopySubstring(this, start, len));
        }
    }
}
