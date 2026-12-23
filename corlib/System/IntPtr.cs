// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/IntPtr.cs
// (adapted for IronNet: the generic-math interfaces are not implemented).

namespace System
{
    public unsafe struct IntPtr : IComparable, IFormattable, IComparable<IntPtr>, IEquatable<IntPtr>
    {
        // The runtime reads this field when it converts between pointers and native integers.
        private readonly void* _value;

        public static readonly IntPtr Zero;

        public IntPtr(int value)
        {
            _value = (void*)value;
        }

        public IntPtr(long value)
        {
            _value = (void*)checked((nint)value);
        }

        public IntPtr(void* value)
        {
            _value = value;
        }

        public static int Size => sizeof(void*);

        public static IntPtr MaxValue => new IntPtr(sizeof(void*) == 4 ? int.MaxValue : long.MaxValue);

        public static IntPtr MinValue => new IntPtr(sizeof(void*) == 4 ? int.MinValue : long.MinValue);

        public override bool Equals(object obj)
        {
            return obj is IntPtr other && _value == other._value;
        }

        public bool Equals(IntPtr other)
        {
            return _value == other._value;
        }

        public override int GetHashCode()
        {
            long value = (long)_value;
            return unchecked((int)value) ^ (int)(value >> 32);
        }

        public int CompareTo(object value)
        {
            if (value is IntPtr other)
            {
                return CompareTo(other);
            }
            else if (value is null)
            {
                return 1;
            }

            throw new ArgumentException(SR.Arg_MustBeIntPtr);
        }

        public int CompareTo(IntPtr value)
        {
            long left = (long)_value;
            long right = (long)value._value;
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

        public int ToInt32()
        {
            return checked((int)(long)_value);
        }

        public long ToInt64()
        {
            return (long)_value;
        }

        public void* ToPointer()
        {
            return _value;
        }

        public static explicit operator IntPtr(int value)
        {
            return new IntPtr(value);
        }

        public static explicit operator IntPtr(long value)
        {
            return new IntPtr(value);
        }

        public static explicit operator IntPtr(void* value)
        {
            return new IntPtr(value);
        }

        public static explicit operator void*(IntPtr value)
        {
            return value._value;
        }

        public static explicit operator int(IntPtr value)
        {
            return checked((int)(long)value._value);
        }

        public static explicit operator long(IntPtr value)
        {
            return (long)value._value;
        }

        public static bool operator ==(IntPtr value1, IntPtr value2)
        {
            return value1._value == value2._value;
        }

        public static bool operator !=(IntPtr value1, IntPtr value2)
        {
            return value1._value != value2._value;
        }

        public static IntPtr Add(IntPtr pointer, int offset)
        {
            return pointer + offset;
        }

        public static IntPtr operator +(IntPtr pointer, int offset)
        {
            return new IntPtr((byte*)pointer._value + offset);
        }

        public static IntPtr Subtract(IntPtr pointer, int offset)
        {
            return pointer - offset;
        }

        public static IntPtr operator -(IntPtr pointer, int offset)
        {
            return new IntPtr((byte*)pointer._value - offset);
        }

        public override string ToString()
        {
            return ((long)_value).ToString();
        }

        public string ToString(string format)
        {
            return ((long)_value).ToString(format);
        }

        public string ToString(IFormatProvider provider)
        {
            return ((long)_value).ToString(provider);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return sizeof(void*) == 4 ? ((int)(long)_value).ToString(format, provider) : ((long)_value).ToString(format, provider);
        }
    }
}
