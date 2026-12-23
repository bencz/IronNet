// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/UIntPtr.cs
// (adapted for IronNet: the generic-math interfaces are not implemented).

namespace System
{
    public unsafe struct UIntPtr : IComparable, IFormattable, IComparable<UIntPtr>, IEquatable<UIntPtr>
    {
        // The runtime reads this field when it converts between pointers and native integers.
        private readonly void* _value;

        public static readonly UIntPtr Zero;

        public UIntPtr(uint value)
        {
            _value = (void*)value;
        }

        public UIntPtr(ulong value)
        {
            _value = (void*)checked((nuint)value);
        }

        public UIntPtr(void* value)
        {
            _value = value;
        }

        public static int Size => sizeof(void*);

        public static UIntPtr MaxValue => new UIntPtr(sizeof(void*) == 4 ? uint.MaxValue : ulong.MaxValue);

        public static UIntPtr MinValue => new UIntPtr(0u);

        public override bool Equals(object obj)
        {
            return obj is UIntPtr other && _value == other._value;
        }

        public bool Equals(UIntPtr other)
        {
            return _value == other._value;
        }

        public override int GetHashCode()
        {
            ulong value = (ulong)_value;
            return unchecked((int)value) ^ (int)(value >> 32);
        }

        public int CompareTo(object value)
        {
            if (value is UIntPtr other)
            {
                return CompareTo(other);
            }
            else if (value is null)
            {
                return 1;
            }

            throw new ArgumentException(SR.Arg_MustBeUIntPtr);
        }

        public int CompareTo(UIntPtr value)
        {
            ulong left = (ulong)_value;
            ulong right = (ulong)value._value;
            if (left < right)
            {
                return -1;
            }
            if (left > right)
            {
                return 1;
            }
            return 0;
        }

        public uint ToUInt32()
        {
            return checked((uint)(ulong)_value);
        }

        public ulong ToUInt64()
        {
            return (ulong)_value;
        }

        public void* ToPointer()
        {
            return _value;
        }

        public static explicit operator UIntPtr(uint value)
        {
            return new UIntPtr(value);
        }

        public static explicit operator UIntPtr(ulong value)
        {
            return new UIntPtr(value);
        }

        public static explicit operator UIntPtr(void* value)
        {
            return new UIntPtr(value);
        }

        public static explicit operator void*(UIntPtr value)
        {
            return value._value;
        }

        public static explicit operator uint(UIntPtr value)
        {
            return checked((uint)(ulong)value._value);
        }

        public static explicit operator ulong(UIntPtr value)
        {
            return (ulong)value._value;
        }

        public static bool operator ==(UIntPtr value1, UIntPtr value2)
        {
            return value1._value == value2._value;
        }

        public static bool operator !=(UIntPtr value1, UIntPtr value2)
        {
            return value1._value != value2._value;
        }

        public static UIntPtr Add(UIntPtr pointer, int offset)
        {
            return pointer + offset;
        }

        public static UIntPtr operator +(UIntPtr pointer, int offset)
        {
            return new UIntPtr((byte*)pointer._value + offset);
        }

        public static UIntPtr Subtract(UIntPtr pointer, int offset)
        {
            return pointer - offset;
        }

        public static UIntPtr operator -(UIntPtr pointer, int offset)
        {
            return new UIntPtr((byte*)pointer._value - offset);
        }

        public override string ToString()
        {
            return ((ulong)_value).ToString();
        }

        public string ToString(string format)
        {
            return ((ulong)_value).ToString(format);
        }

        public string ToString(IFormatProvider provider)
        {
            return ((ulong)_value).ToString(provider);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return sizeof(void*) == 4 ? ((uint)(ulong)_value).ToString(format, provider) : ((ulong)_value).ToString(format, provider);
        }
    }
}
