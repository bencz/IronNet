// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/String.cs
// (adapted for IronNet: the runtime allocates strings and implements the constructors; bulk copies go through
// SpanHelpers).

using System.Collections;
using System.Collections.Generic;
using System.Runtime.CompilerServices;

namespace System
{
    // A string is its UInt32 length followed by its UTF-16 code units (src/corlib/string.c, iron_string_get_chars); the
    // corlib reaches the characters through fixed pointers (RuntimeHelpers.OffsetToStringData).
    public sealed partial class String : IComparable, IConvertible, IEnumerable, IEnumerable<char>, IComparable<string>, IEquatable<string>, ICloneable
    {
        public static readonly string Empty = "";

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern String(char c, int count);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern String(char[] value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public extern String(char[] value, int startIndex, int length);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public unsafe extern String(char* value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public unsafe extern String(char* value, int startIndex, int length);

        public extern int Length
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        [IndexerName("Chars")]
        public extern char this[int index]
        {
            [MethodImpl(MethodImplOptions.InternalCall)]
            get;
        }

        // A new string of length code units, all zero.
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern string FastAllocateString(int length);

        // The runtime's intern table, shared with string literals.
        public static string Intern(string str)
        {
            ArgumentNullException.ThrowIfNull(str);
            return InternCore(str);
        }

        public static string IsInterned(string str)
        {
            ArgumentNullException.ThrowIfNull(str);
            return IsInternedCore(str);
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern string InternCore(string str);

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern string IsInternedCore(string str);

        public object Clone()
        {
            return this;
        }

        public static unsafe string Copy(string str)
        {
            ArgumentNullException.ThrowIfNull(str);

            string result = FastAllocateString(str.Length);
            fixed (char* destination = result)
            fixed (char* source = str)
            {
                SpanHelpers.CopyChars(destination, source, str.Length);
            }
            return result;
        }

        public unsafe void CopyTo(int sourceIndex, char[] destination, int destinationIndex, int count)
        {
            ArgumentNullException.ThrowIfNull(destination);
            ArgumentOutOfRangeException.ThrowIfNegative(count);
            ArgumentOutOfRangeException.ThrowIfNegative(sourceIndex);
            ArgumentOutOfRangeException.ThrowIfGreaterThan(count, Length - sourceIndex, nameof(sourceIndex));
            ArgumentOutOfRangeException.ThrowIfGreaterThan(destinationIndex, destination.Length - count);
            ArgumentOutOfRangeException.ThrowIfNegative(destinationIndex);

            if (count == 0)
            {
                return;
            }
            fixed (char* source = this)
            fixed (char* target = &destination[destinationIndex])
            {
                SpanHelpers.CopyChars(target, source + sourceIndex, count);
            }
        }

        public unsafe char[] ToCharArray()
        {
            if (Length == 0)
            {
                return Array.Empty<char>();
            }

            char[] chars = new char[Length];
            fixed (char* source = this)
            fixed (char* destination = &chars[0])
            {
                SpanHelpers.CopyChars(destination, source, Length);
            }
            return chars;
        }

        public unsafe char[] ToCharArray(int startIndex, int length)
        {
            ArgumentOutOfRangeException.ThrowIfGreaterThan((uint)startIndex, (uint)Length, nameof(startIndex));
            ArgumentOutOfRangeException.ThrowIfGreaterThan(startIndex, Length - length);

            if (length <= 0)
            {
                ArgumentOutOfRangeException.ThrowIfNegative(length);
                return Array.Empty<char>();
            }

            char[] chars = new char[length];
            fixed (char* source = this)
            fixed (char* destination = &chars[0])
            {
                SpanHelpers.CopyChars(destination, source + startIndex, length);
            }
            return chars;
        }

        public static bool IsNullOrEmpty(string value)
        {
            return value == null || value.Length == 0;
        }

        public static bool IsNullOrWhiteSpace(string value)
        {
            if (value == null)
            {
                return true;
            }

            for (int i = 0; i < value.Length; i++)
            {
                if (!char.IsWhiteSpace(value[i]))
                {
                    return false;
                }
            }

            return true;
        }

        public override string ToString()
        {
            return this;
        }

        public string ToString(IFormatProvider provider)
        {
            return this;
        }

        public CharEnumerator GetEnumerator()
        {
            return new CharEnumerator(this);
        }

        IEnumerator<char> IEnumerable<char>.GetEnumerator()
        {
            return new CharEnumerator(this);
        }

        IEnumerator IEnumerable.GetEnumerator()
        {
            return new CharEnumerator(this);
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.String;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            return Convert.ToBoolean(this, provider);
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            return Convert.ToChar(this, provider);
        }

        sbyte IConvertible.ToSByte(IFormatProvider provider)
        {
            return Convert.ToSByte(this, provider);
        }

        byte IConvertible.ToByte(IFormatProvider provider)
        {
            return Convert.ToByte(this, provider);
        }

        short IConvertible.ToInt16(IFormatProvider provider)
        {
            return Convert.ToInt16(this, provider);
        }

        ushort IConvertible.ToUInt16(IFormatProvider provider)
        {
            return Convert.ToUInt16(this, provider);
        }

        int IConvertible.ToInt32(IFormatProvider provider)
        {
            return Convert.ToInt32(this, provider);
        }

        uint IConvertible.ToUInt32(IFormatProvider provider)
        {
            return Convert.ToUInt32(this, provider);
        }

        long IConvertible.ToInt64(IFormatProvider provider)
        {
            return Convert.ToInt64(this, provider);
        }

        ulong IConvertible.ToUInt64(IFormatProvider provider)
        {
            return Convert.ToUInt64(this, provider);
        }

        float IConvertible.ToSingle(IFormatProvider provider)
        {
            return Convert.ToSingle(this, provider);
        }

        double IConvertible.ToDouble(IFormatProvider provider)
        {
            return Convert.ToDouble(this, provider);
        }

        decimal IConvertible.ToDecimal(IFormatProvider provider)
        {
            return Convert.ToDecimal(this, provider);
        }

        // .NET parses the string with DateTime.Parse, which this corlib does not have yet.
        DateTime IConvertible.ToDateTime(IFormatProvider provider)
        {
            throw new PlatformNotSupportedException(SR.PlatformNotSupported_DateTimeParsing);
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
