// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Int64.cs
// (adapted for IronNet: the generic-math interfaces are not implemented; parsing goes through Number.TryParseInteger).

using System.Globalization;

namespace System
{
    public struct Int64 : IComparable, IConvertible, IFormattable, IComparable<long>, IEquatable<long>
    {
        public const long MaxValue = 9223372036854775807;
        public const long MinValue = -9223372036854775808;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is long))
            {
                throw new ArgumentException(SR.Arg_MustBeInt64);
            }

            return CompareTo((long)value);
        }

        public int CompareTo(long value)
        {
            if (this < value)
            {
                return -1;
            }
            if (this > value)
            {
                return 1;
            }
            return 0;
        }

        public override bool Equals(object obj)
        {
            if (!(obj is long))
            {
                return false;
            }
            return this == (long)obj;
        }

        public bool Equals(long obj)
        {
            return this == obj;
        }

        public override int GetHashCode()
        {
            return unchecked((int)this) ^ (int)(this >> 32);
        }

        public override string ToString()
        {
            return Number.Int64ToDecStr(this);
        }

        public string ToString(string format)
        {
            return ToString(format, null);
        }

        public string ToString(IFormatProvider provider)
        {
            return Number.FormatInt64(this, null, provider);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return Number.FormatInt64(this, format, provider);
        }

        public static long Parse(string s)
        {
            return Parse(s, NumberStyles.Integer, null);
        }

        public static long Parse(string s, NumberStyles style)
        {
            return Parse(s, style, null);
        }

        public static long Parse(string s, IFormatProvider provider)
        {
            return Parse(s, NumberStyles.Integer, provider);
        }

        public static long Parse(string s, NumberStyles style, IFormatProvider provider)
        {
            ArgumentNullException.ThrowIfNull(s);
            NumberFormatInfo.ValidateParseStyleInteger(style);

            Number.ParsingStatus status = TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out long result);
            if (status == Number.ParsingStatus.Failed)
            {
                Number.ThrowFormatException(s);
            }
            if (status == Number.ParsingStatus.Overflow)
            {
                throw new OverflowException(SR.Overflow_Int64);
            }
            return result;
        }

        public static bool TryParse(string s, out long result)
        {
            return TryParse(s, NumberStyles.Integer, null, out result);
        }

        public static bool TryParse(string s, IFormatProvider provider, out long result)
        {
            return TryParse(s, NumberStyles.Integer, provider, out result);
        }

        public static bool TryParse(string s, NumberStyles style, IFormatProvider provider, out long result)
        {
            NumberFormatInfo.ValidateParseStyleInteger(style);

            if (s is null)
            {
                result = 0;
                return false;
            }
            return TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out result) == Number.ParsingStatus.OK;
        }

        private static Number.ParsingStatus TryParseCore(string s, NumberStyles style, NumberFormatInfo info, out long result)
        {
            result = 0;
            Number.ParsingStatus status = Number.TryParseInteger(s, style, info, 19, 64, true, out ulong magnitude, out bool isNegative);
            if (status != Number.ParsingStatus.OK)
            {
                return status;
            }

            if (isNegative)
            {
                if (magnitude > 0x8000000000000000ul)
                {
                    return Number.ParsingStatus.Overflow;
                }
                result = unchecked((long)(0ul - magnitude));
                return Number.ParsingStatus.OK;
            }
            if (magnitude > 0x7FFFFFFFFFFFFFFFul && (style & (NumberStyles.AllowHexSpecifier | NumberStyles.AllowBinarySpecifier)) == 0)
            {
                return Number.ParsingStatus.Overflow;
            }
            result = unchecked((long)magnitude);
            return Number.ParsingStatus.OK;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Int64;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            return Convert.ToBoolean(this);
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            return Convert.ToChar(this);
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
            return this;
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
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Int64", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
