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

        // The value as a signed integer: a pointer converts to long unsigned (conv.u8), so it goes through nint
        // (conv.i, then conv.i8), which keeps the sign on 32-bit targets.
        private long Signed => (nint)_value;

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
            long value = Signed;
            return sizeof(void*) == 4 ? (int)value : value.GetHashCode();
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
            long left = Signed;
            long right = value.Signed;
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
            return checked((int)Signed);
        }

        public long ToInt64()
        {
            return Signed;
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
            return checked((int)value.Signed);
        }

        public static explicit operator long(IntPtr value)
        {
            return value.Signed;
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
            return ToString(null, null);
        }

        public string ToString(string format)
        {
            return ToString(format, null);
        }

        public string ToString(IFormatProvider provider)
        {
            return ToString(null, provider);
        }

        // Formatted as the native-size integer, so that "X" gives 8 digits on a 32-bit target, as .NET's nint_t.
        public string ToString(string format, IFormatProvider provider)
        {
            return sizeof(void*) == 4 ? ((int)Signed).ToString(format, provider) : Signed.ToString(format, provider);
        }
    }
}
