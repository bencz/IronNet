// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Text/StringBuilder.cs
// and Text/ValueStringBuilder.AppendFormat.cs (adapted for IronNet: one contiguous buffer instead of a chunk list,
// copies through SpanHelpers; the argument checks, messages and composite-format parsing are those of .NET).

using System.Runtime.CompilerServices;

namespace System.Text
{
    public sealed class StringBuilder
    {
        private const int DefaultCapacity = 16;

        private char[] _chars;
        private int _length;
        private readonly int _maxCapacity;

        public StringBuilder()
            : this(DefaultCapacity)
        {
        }

        public StringBuilder(int capacity)
            : this(capacity, int.MaxValue)
        {
        }

        public StringBuilder(int capacity, int maxCapacity)
        {
            if (capacity > maxCapacity)
            {
                throw new ArgumentOutOfRangeException(nameof(capacity), SR.ArgumentOutOfRange_Capacity);
            }
            ArgumentOutOfRangeException.ThrowIfNegativeOrZero(maxCapacity);
            ArgumentOutOfRangeException.ThrowIfNegative(capacity);

            if (capacity == 0)
            {
                capacity = Math.Min(DefaultCapacity, maxCapacity);
            }

            _maxCapacity = maxCapacity;
            _chars = new char[capacity];
        }

        public StringBuilder(string value)
            : this(value, DefaultCapacity)
        {
        }

        public StringBuilder(string value, int capacity)
            : this(value, 0, value?.Length ?? 0, capacity)
        {
        }

        public StringBuilder(string value, int startIndex, int length, int capacity)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(capacity);
            ArgumentOutOfRangeException.ThrowIfNegative(length);
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);

            value = value ?? string.Empty;

            if (startIndex > value.Length - length)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_IndexLength);
            }

            _maxCapacity = int.MaxValue;
            if (capacity == 0)
            {
                capacity = DefaultCapacity;
            }
            capacity = Math.Max(capacity, length);

            _chars = new char[capacity];
            CopyFromString(value, startIndex, 0, length);
            _length = length;
        }

        public int Capacity
        {
            get => _chars.Length;
            set
            {
                ArgumentOutOfRangeException.ThrowIfNegative(value);
                if (value > MaxCapacity)
                {
                    throw new ArgumentOutOfRangeException(nameof(value), SR.ArgumentOutOfRange_Capacity);
                }
                if (value < Length)
                {
                    throw new ArgumentOutOfRangeException(nameof(value), SR.ArgumentOutOfRange_SmallCapacity);
                }

                if (Capacity != value)
                {
                    char[] newArray = new char[value];
                    Array.Copy(_chars, newArray, _length);
                    _chars = newArray;
                }
            }
        }

        public int MaxCapacity => _maxCapacity;

        public int EnsureCapacity(int capacity)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(capacity);

            if (Capacity < capacity)
            {
                Capacity = capacity;
            }
            return Capacity;
        }

        public int Length
        {
            get => _length;
            set
            {
                ArgumentOutOfRangeException.ThrowIfNegative(value);

                if (value > MaxCapacity)
                {
                    throw new ArgumentOutOfRangeException(nameof(value), SR.ArgumentOutOfRange_SmallCapacity);
                }

                int delta = value - _length;
                if (delta > 0)
                {
                    Append('\0', delta);
                }
                else
                {
                    _length = value;
                }
            }
        }

        [IndexerName("Chars")]
        public char this[int index]
        {
            get
            {
                if ((uint)index >= (uint)_length)
                {
                    throw new IndexOutOfRangeException();
                }
                return _chars[index];
            }
            set
            {
                if ((uint)index >= (uint)_length)
                {
                    throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLess);
                }
                _chars[index] = value;
            }
        }

        // Makes room for additional more characters: grows to at least double the length, as .NET's chunks do, within
        // MaxCapacity.
        // Past the maximum capacity, appends of a run of chars fail as .NET's AppendWithExpansion does (named by
        // overflowParamName, "The length cannot be greater than the capacity."), the others as its ExpandByABlock and
        // MakeRoom do (null: "requiredLength", "capacity was less than the current size.").
        private void Grow(int additional, string overflowParamName = null)
        {
            long required = (long)_length + additional;
            if (required > _maxCapacity)
            {
                if (overflowParamName != null)
                {
                    throw new ArgumentOutOfRangeException(overflowParamName, SR.ArgumentOutOfRange_LengthGreaterThanCapacity);
                }
                throw new ArgumentOutOfRangeException("requiredLength", SR.ArgumentOutOfRange_SmallCapacity);
            }

            long newCapacity = Math.Max(required, Math.Min((long)_chars.Length * 2, (long)_maxCapacity));
            newCapacity = Math.Max(newCapacity, DefaultCapacity);
            if (newCapacity > _maxCapacity)
            {
                newCapacity = _maxCapacity;
            }
            char[] newArray = new char[(int)newCapacity];
            Array.Copy(_chars, newArray, _length);
            _chars = newArray;
        }

        private unsafe void CopyFromString(string source, int sourceIndex, int destinationIndex, int count)
        {
            if (count == 0)
            {
                return;
            }
            fixed (char* destination = &_chars[destinationIndex])
            fixed (char* chars = source)
            {
                SpanHelpers.CopyChars(destination, chars + sourceIndex, count);
            }
        }

        // Opens a gap of count characters at index, moving the tail; the caller fills it.
        private void MakeRoom(int index, int count)
        {
            if (count > _chars.Length - _length)
            {
                Grow(count);
            }
            Array.Copy(_chars, index, _chars, index + count, _length - index);
            _length += count;
        }

        public StringBuilder Append(char value)
        {
            if (_length == _chars.Length)
            {
                Grow(1);
            }
            _chars[_length++] = value;
            return this;
        }

        public unsafe StringBuilder Append(char value, int repeatCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(repeatCount);

            if (repeatCount == 0)
            {
                return this;
            }

            if (repeatCount > _chars.Length - _length)
            {
                Grow(repeatCount, "repeatCount");
            }
            fixed (char* destination = &_chars[_length])
            {
                SpanHelpers.Fill(destination, value, repeatCount);
            }
            _length += repeatCount;
            return this;
        }

        // Appends count characters for System.Number: the ASCII digits of digits from start up to its zero byte, then '0';
        // returns the number of digits taken.
        internal int AppendDigits(byte[] digits, int start, int count)
        {
            if (count > _chars.Length - _length)
            {
                Grow(count, "valueCount");
            }
            char[] chars = _chars;
            int position = _length;
            int next = start;
            for (int i = 0; i < count; i++)
            {
                byte digit = digits[next];
                if (digit != 0)
                {
                    chars[position + i] = (char)digit;
                    next++;
                }
                else
                {
                    chars[position + i] = '0';
                }
            }
            _length = position + count;
            return next - start;
        }

        public StringBuilder Append(string value)
        {
            if (value != null && value.Length != 0)
            {
                int count = value.Length;
                if (count > _chars.Length - _length)
                {
                    Grow(count, "valueCount");
                }
                CopyFromString(value, 0, _length, count);
                _length += count;
            }
            return this;
        }

        public StringBuilder Append(string value, int startIndex, int count)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(count);

            if (value == null)
            {
                if (startIndex == 0 && count == 0)
                {
                    return this;
                }
                throw new ArgumentNullException(nameof(value));
            }

            if (count != 0)
            {
                if (startIndex > value.Length - count)
                {
                    throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
                }

                if (count > _chars.Length - _length)
                {
                    Grow(count, "valueCount");
                }
                CopyFromString(value, startIndex, _length, count);
                _length += count;
            }

            return this;
        }

        public StringBuilder Append(char[] value)
        {
            if (value != null && value.Length != 0)
            {
                AppendChars(value, 0, value.Length);
            }
            return this;
        }

        public StringBuilder Append(char[] value, int startIndex, int charCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);

            if (value == null)
            {
                if (startIndex == 0 && charCount == 0)
                {
                    return this;
                }
                throw new ArgumentNullException(nameof(value));
            }
            if (charCount > value.Length - startIndex)
            {
                throw new ArgumentOutOfRangeException(nameof(charCount), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (charCount != 0)
            {
                AppendChars(value, startIndex, charCount);
            }

            return this;
        }

        private void AppendChars(char[] value, int startIndex, int count)
        {
            if (count > _chars.Length - _length)
            {
                Grow(count, "valueCount");
            }
            Array.Copy(value, startIndex, _chars, _length, count);
            _length += count;
        }

        public unsafe StringBuilder Append(char* value, int valueCount)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(valueCount);
            if (valueCount == 0)
            {
                return this;
            }
            if (value == null)
            {
                throw new NullReferenceException();
            }

            if (valueCount > _chars.Length - _length)
            {
                Grow(valueCount, "valueCount");
            }
            fixed (char* destination = &_chars[_length])
            {
                SpanHelpers.CopyChars(destination, value, valueCount);
            }
            _length += valueCount;
            return this;
        }

        public StringBuilder Append(StringBuilder value)
        {
            if (value != null && value.Length != 0)
            {
                AppendChars(value._chars, 0, value._length);
            }
            return this;
        }

        public StringBuilder Append(StringBuilder value, int startIndex, int count)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(count);

            if (value == null)
            {
                if (startIndex == 0 && count == 0)
                {
                    return this;
                }
                throw new ArgumentNullException(nameof(value));
            }

            if (count == 0)
            {
                return this;
            }

            if (count > value.Length - startIndex)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            AppendChars(value._chars, startIndex, count);
            return this;
        }

        public StringBuilder Append(bool value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(sbyte value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(byte value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(short value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(ushort value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(int value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(uint value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(long value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(ulong value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(float value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(decimal value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(double value)
        {
            return Append(value.ToString());
        }

        public StringBuilder Append(object value)
        {
            return value == null ? this : Append(value.ToString());
        }

        public StringBuilder AppendLine()
        {
            return Append(Environment.NewLine);
        }

        public StringBuilder AppendLine(string value)
        {
            Append(value);
            return Append(Environment.NewLine);
        }

        public StringBuilder AppendFormat(string format, object arg0)
        {
            return AppendFormatHelper(null, format, new object[] { arg0 });
        }

        public StringBuilder AppendFormat(string format, object arg0, object arg1)
        {
            return AppendFormatHelper(null, format, new object[] { arg0, arg1 });
        }

        public StringBuilder AppendFormat(string format, object arg0, object arg1, object arg2)
        {
            return AppendFormatHelper(null, format, new object[] { arg0, arg1, arg2 });
        }

        public StringBuilder AppendFormat(string format, params object[] args)
        {
            if (args == null)
            {
                throw new ArgumentNullException(format == null ? nameof(format) : nameof(args));
            }
            return AppendFormatHelper(null, format, args);
        }

        public StringBuilder AppendFormat(IFormatProvider provider, string format, object arg0)
        {
            return AppendFormatHelper(provider, format, new object[] { arg0 });
        }

        public StringBuilder AppendFormat(IFormatProvider provider, string format, object arg0, object arg1)
        {
            return AppendFormatHelper(provider, format, new object[] { arg0, arg1 });
        }

        public StringBuilder AppendFormat(IFormatProvider provider, string format, object arg0, object arg1, object arg2)
        {
            return AppendFormatHelper(provider, format, new object[] { arg0, arg1, arg2 });
        }

        public StringBuilder AppendFormat(IFormatProvider provider, string format, params object[] args)
        {
            if (args == null)
            {
                throw new ArgumentNullException(format == null ? nameof(format) : nameof(args));
            }
            return AppendFormatHelper(provider, format, args);
        }

        // Undocumented exclusive limits of .NET on an argument hole's index and alignment.
        private const int IndexLimit = 1000000;
        private const int WidthLimit = 1000000;

        internal StringBuilder AppendFormatHelper(IFormatProvider provider, string format, object[] args)
        {
            ArgumentNullException.ThrowIfNull(format);

            ICustomFormatter cf = (ICustomFormatter)provider?.GetFormat(typeof(ICustomFormatter));

            int pos = 0;
            char ch;
            while (true)
            {
                // Copy the text up to the next unescaped opening brace, unescaping doubled braces.
                while (true)
                {
                    if ((uint)pos >= (uint)format.Length)
                    {
                        return this;
                    }

                    int countUntilNextBrace = IndexOfBrace(format, pos);
                    if (countUntilNextBrace < 0)
                    {
                        AppendRange(format, pos, format.Length - pos);
                        return this;
                    }

                    if (countUntilNextBrace != pos)
                    {
                        AppendRange(format, pos, countUntilNextBrace - pos);
                        pos = countUntilNextBrace;
                    }

                    char brace = format[pos];
                    ch = MoveNext(format, ref pos);
                    if (brace == ch)
                    {
                        Append(ch);
                        pos++;
                        continue;
                    }

                    if (brace != '{')
                    {
                        ThrowFormatInvalidString(pos, SR.Format_UnexpectedClosingBrace);
                    }

                    break;
                }

                // An argument hole: index, then an optional ",alignment" and ":format", with spaces allowed around them.
                int width = 0;
                bool leftJustify = false;
                string itemFormat = null;

                int index = ch - '0';
                if ((uint)index >= 10u)
                {
                    ThrowFormatInvalidString(pos, SR.Format_ExpectedAsciiDigit);
                }

                ch = MoveNext(format, ref pos);
                if (ch != '}')
                {
                    while (IsAsciiDigit(ch) && index < IndexLimit)
                    {
                        index = index * 10 + ch - '0';
                        ch = MoveNext(format, ref pos);
                    }

                    while (ch == ' ')
                    {
                        ch = MoveNext(format, ref pos);
                    }

                    if (ch == ',')
                    {
                        do
                        {
                            ch = MoveNext(format, ref pos);
                        }
                        while (ch == ' ');

                        if (ch == '-')
                        {
                            leftJustify = true;
                            ch = MoveNext(format, ref pos);
                        }

                        width = ch - '0';
                        if ((uint)width >= 10u)
                        {
                            ThrowFormatInvalidString(pos, SR.Format_ExpectedAsciiDigit);
                        }
                        ch = MoveNext(format, ref pos);
                        while (IsAsciiDigit(ch) && width < WidthLimit)
                        {
                            width = width * 10 + ch - '0';
                            ch = MoveNext(format, ref pos);
                        }

                        while (ch == ' ')
                        {
                            ch = MoveNext(format, ref pos);
                        }
                    }

                    if (ch != '}')
                    {
                        if (ch != ':')
                        {
                            ThrowFormatInvalidString(pos, SR.Format_UnclosedFormatItem);
                        }

                        int startingPos = pos;
                        while (true)
                        {
                            ch = MoveNext(format, ref pos);

                            if (ch == '}')
                            {
                                break;
                            }

                            if (ch == '{')
                            {
                                ThrowFormatInvalidString(pos, SR.Format_UnclosedFormatItem);
                            }
                        }

                        startingPos++;
                        if (pos - startingPos != 0)
                        {
                            itemFormat = format.Substring(startingPos, pos - startingPos);
                        }
                    }
                }

                pos++;
                string s = null;

                if ((uint)index >= (uint)args.Length)
                {
                    throw new FormatException(SR.Format_IndexOutOfRange);
                }
                object arg = args[index];

                if (cf != null)
                {
                    s = cf.Format(itemFormat, arg, provider);
                }

                if (s == null)
                {
                    if (arg is string text)
                    {
                        s = text;
                    }
                    else if (arg is IFormattable formattableArg)
                    {
                        s = formattableArg.ToString(itemFormat, provider);
                    }
                    else
                    {
                        s = arg?.ToString();
                    }

                    s = s ?? string.Empty;
                }

                if (width <= s.Length)
                {
                    Append(s);
                }
                else if (leftJustify)
                {
                    Append(s);
                    Append(' ', width - s.Length);
                }
                else
                {
                    Append(' ', width - s.Length);
                    Append(s);
                }
            }
        }

        private static readonly char[] s_braces = new char[] { '{', '}' };

        // The index of the first brace of format at or after start, or -1.
        private static unsafe int IndexOfBrace(string format, int start)
        {
            fixed (char* chars = format)
            fixed (char* braces = s_braces)
            {
                int index = SpanHelpers.IndexOfAnyChar(chars + start, format.Length - start, braces, 2);
                return index < 0 ? -1 : start + index;
            }
        }

        // Appends value[startIndex, startIndex + count), a range the caller has validated.
        private void AppendRange(string value, int startIndex, int count)
        {
            if (count > _chars.Length - _length)
            {
                Grow(count, "valueCount");
            }
            CopyFromString(value, startIndex, _length, count);
            _length += count;
        }

        private static bool IsAsciiDigit(char c)
        {
            return c >= '0' && c <= '9';
        }

        private static char MoveNext(string format, ref int pos)
        {
            pos++;
            if ((uint)pos >= (uint)format.Length)
            {
                ThrowFormatInvalidString(pos, SR.Format_UnclosedFormatItem);
            }
            return format[pos];
        }

        private static void ThrowFormatInvalidString(int offset, string reason)
        {
            throw new FormatException(SR.Format(SR.Format_InvalidStringWithOffsetAndReason, offset, reason));
        }

        public StringBuilder Insert(int index, string value)
        {
            if ((uint)index > (uint)Length)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (value != null && value.Length != 0)
            {
                MakeRoom(index, value.Length);
                CopyFromString(value, 0, index, value.Length);
            }

            return this;
        }

        public StringBuilder Insert(int index, string value, int count)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(count);

            int currentLength = Length;
            if ((uint)index > (uint)currentLength)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (value == null || value.Length == 0 || count == 0)
            {
                return this;
            }

            long insertingChars = (long)value.Length * count;
            if (insertingChars > MaxCapacity - Length)
            {
                throw new OutOfMemoryException();
            }

            MakeRoom(index, (int)insertingChars);
            for (int i = 0; i < count; i++)
            {
                CopyFromString(value, 0, index + i * value.Length, value.Length);
            }

            return this;
        }

        public StringBuilder Insert(int index, char[] value)
        {
            if ((uint)index > (uint)Length)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (value != null && value.Length != 0)
            {
                MakeRoom(index, value.Length);
                Array.Copy(value, 0, _chars, index, value.Length);
            }

            return this;
        }

        public StringBuilder Insert(int index, char[] value, int startIndex, int charCount)
        {
            int currentLength = Length;
            if ((uint)index > (uint)currentLength)
            {
                throw new ArgumentOutOfRangeException(nameof(index), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (value == null)
            {
                if (startIndex == 0 && charCount == 0)
                {
                    return this;
                }
                throw new ArgumentNullException(nameof(value));
            }

            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            ArgumentOutOfRangeException.ThrowIfNegative(charCount);
            if (startIndex > value.Length - charCount)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (charCount > 0)
            {
                MakeRoom(index, charCount);
                Array.Copy(value, startIndex, _chars, index, charCount);
            }

            return this;
        }

        public StringBuilder Insert(int index, char value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, bool value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, sbyte value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, byte value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, short value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, ushort value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, int value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, uint value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, long value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, ulong value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, float value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, decimal value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, double value)
        {
            return Insert(index, value.ToString(), 1);
        }

        public StringBuilder Insert(int index, object value)
        {
            return value == null ? this : Insert(index, value.ToString(), 1);
        }

        public StringBuilder Remove(int startIndex, int length)
        {
            ArgumentOutOfRangeException.ThrowIfNegative(length);
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            if (length > Length - startIndex)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (length > 0)
            {
                Array.Copy(_chars, startIndex + length, _chars, startIndex, _length - startIndex - length);
                _length -= length;
            }

            return this;
        }

        public StringBuilder Replace(char oldChar, char newChar)
        {
            return Replace(oldChar, newChar, 0, Length);
        }

        public StringBuilder Replace(char oldChar, char newChar, int startIndex, int count)
        {
            int currentLength = Length;
            if ((uint)startIndex > (uint)currentLength)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (count < 0 || startIndex > currentLength - count)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            int endIndex = startIndex + count;
            for (int i = startIndex; i < endIndex; i++)
            {
                if (_chars[i] == oldChar)
                {
                    _chars[i] = newChar;
                }
            }

            return this;
        }

        public StringBuilder Replace(string oldValue, string newValue)
        {
            return Replace(oldValue, newValue, 0, Length);
        }

        public StringBuilder Replace(string oldValue, string newValue, int startIndex, int count)
        {
            ArgumentException.ThrowIfNullOrEmpty(oldValue);

            int currentLength = Length;
            if ((uint)startIndex > (uint)currentLength)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (count < 0 || startIndex > currentLength - count)
            {
                throw new ArgumentOutOfRangeException(nameof(count), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            newValue = newValue ?? string.Empty;
            string segment = new string(_chars, startIndex, count);
            string replaced = segment.Replace(oldValue, newValue);
            if (!ReferenceEquals(replaced, segment))
            {
                Remove(startIndex, count);
                Insert(startIndex, replaced);
            }

            return this;
        }

        public StringBuilder Clear()
        {
            Length = 0;
            return this;
        }

        public void CopyTo(int sourceIndex, char[] destination, int destinationIndex, int count)
        {
            ArgumentNullException.ThrowIfNull(destination);
            ArgumentOutOfRangeException.ThrowIfNegative(destinationIndex);

            if (destinationIndex > destination.Length - count)
            {
                throw new ArgumentException(SR.ArgumentOutOfRange_OffsetOut);
            }

            ArgumentOutOfRangeException.ThrowIfNegative(count);

            if ((uint)sourceIndex > (uint)Length)
            {
                throw new ArgumentOutOfRangeException(nameof(sourceIndex), SR.ArgumentOutOfRange_IndexMustBeLessOrEqual);
            }

            if (sourceIndex > Length - count)
            {
                throw new ArgumentException(SR.Arg_LongerThanSrcString);
            }

            Array.Copy(_chars, sourceIndex, destination, destinationIndex, count);
        }

        public bool Equals(StringBuilder sb)
        {
            if (sb == null || Length != sb.Length)
            {
                return false;
            }
            if (sb == this)
            {
                return true;
            }

            for (int i = 0; i < _length; i++)
            {
                if (_chars[i] != sb._chars[i])
                {
                    return false;
                }
            }
            return true;
        }

        public override string ToString()
        {
            return _length == 0 ? string.Empty : new string(_chars, 0, _length);
        }

        public string ToString(int startIndex, int length)
        {
            int currentLength = Length;
            ArgumentOutOfRangeException.ThrowIfNegative(startIndex);
            if (startIndex > currentLength)
            {
                throw new ArgumentOutOfRangeException(nameof(startIndex), SR.ArgumentOutOfRange_StartIndexLargerThanLength);
            }
            ArgumentOutOfRangeException.ThrowIfNegative(length);
            if (startIndex > currentLength - length)
            {
                throw new ArgumentOutOfRangeException(nameof(length), SR.ArgumentOutOfRange_IndexLength);
            }

            return length == 0 ? string.Empty : new string(_chars, startIndex, length);
        }
    }
}
