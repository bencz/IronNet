// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Boolean.cs
// (adapted for IronNet).

namespace System
{
    public struct Boolean : IComparable, IConvertible, IComparable<bool>, IEquatable<bool>
    {
        internal const int True = 1;
        internal const int False = 0;

        internal const string TrueLiteral = "True";
        internal const string FalseLiteral = "False";

        public static readonly string TrueString = TrueLiteral;
        public static readonly string FalseString = FalseLiteral;

        public override int GetHashCode()
        {
            return this ? True : False;
        }

        public override string ToString()
        {
            return this ? TrueLiteral : FalseLiteral;
        }

        public string ToString(IFormatProvider provider)
        {
            return ToString();
        }

        public override bool Equals(object obj)
        {
            if (!(obj is bool))
            {
                return false;
            }

            return this == (bool)obj;
        }

        public bool Equals(bool obj)
        {
            return this == obj;
        }

        public int CompareTo(object obj)
        {
            if (obj == null)
            {
                return 1;
            }
            if (!(obj is bool))
            {
                throw new ArgumentException(SR.Arg_MustBeBoolean);
            }

            return CompareTo((bool)obj);
        }

        public int CompareTo(bool value)
        {
            if (this == value)
            {
                return 0;
            }
            else if (this == false)
            {
                return -1;
            }
            return 1;
        }

        public static bool Parse(string value)
        {
            ArgumentNullException.ThrowIfNull(value);

            if (!TryParse(value, out bool result))
            {
                throw new FormatException(SR.Format(SR.Format_BadBoolean, value));
            }
            return result;
        }

        // "True" and "False" in any case, with white space and zero characters around them.
        public static bool TryParse(string value, out bool result)
        {
            result = false;
            if (value == null)
            {
                return false;
            }

            int start = 0;
            while (start < value.Length && (char.IsWhiteSpace(value[start]) || value[start] == '\0'))
            {
                start++;
            }

            int end = value.Length - 1;
            while (end >= start && (char.IsWhiteSpace(value[end]) || value[end] == '\0'))
            {
                end--;
            }

            int length = end - start + 1;
            if (length == TrueLiteral.Length && string.Compare(value, start, TrueLiteral, 0, length, StringComparison.OrdinalIgnoreCase) == 0)
            {
                result = true;
                return true;
            }

            return length == FalseLiteral.Length && string.Compare(value, start, FalseLiteral, 0, length, StringComparison.OrdinalIgnoreCase) == 0;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Boolean;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            return this;
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Boolean", "Char"));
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
            return Convert.ToSingle(this);
        }

        double IConvertible.ToDouble(IFormatProvider provider)
        {
            return Convert.ToDouble(this);
        }

        decimal IConvertible.ToDecimal(IFormatProvider provider)
        {
            return Convert.ToDecimal(this);
        }

        DateTime IConvertible.ToDateTime(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Boolean", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
