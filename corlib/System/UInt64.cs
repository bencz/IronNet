// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/UInt64.cs
// (adapted for IronNet: the generic-math interfaces are not implemented; parsing goes through Number.TryParseInteger).

using System.Globalization;

namespace System
{
    public struct UInt64 : IComparable, IConvertible, IFormattable, IComparable<ulong>, IEquatable<ulong>
    {
        public const ulong MaxValue = 18446744073709551615;
        public const ulong MinValue = 0;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is ulong))
            {
                throw new ArgumentException(SR.Arg_MustBeUInt64);
            }

            return CompareTo((ulong)value);
        }

        public int CompareTo(ulong value)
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
            if (!(obj is ulong))
            {
                return false;
            }
            return this == (ulong)obj;
        }

        public bool Equals(ulong obj)
        {
            return this == obj;
        }

        public override int GetHashCode()
        {
            return ((int)this) ^ (int)(this >> 32);
        }

        public override string ToString()
        {
            return Number.UInt64ToDecStr(this);
        }

        public string ToString(string format)
        {
            return ToString(format, null);
        }

        public string ToString(IFormatProvider provider)
        {
            return Number.UInt64ToDecStr(this);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return Number.FormatUInt64(this, format, provider);
        }

        public static ulong Parse(string s)
        {
            return Parse(s, NumberStyles.Integer, null);
        }

        public static ulong Parse(string s, NumberStyles style)
        {
            return Parse(s, style, null);
        }

        public static ulong Parse(string s, IFormatProvider provider)
        {
            return Parse(s, NumberStyles.Integer, provider);
        }

        public static ulong Parse(string s, NumberStyles style, IFormatProvider provider)
        {
            ArgumentNullException.ThrowIfNull(s);
            NumberFormatInfo.ValidateParseStyleInteger(style);

            Number.ParsingStatus status = TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out ulong result);
            if (status == Number.ParsingStatus.Failed)
            {
                Number.ThrowFormatException(s);
            }
            if (status == Number.ParsingStatus.Overflow)
            {
                throw new OverflowException(SR.Overflow_UInt64);
            }
            return result;
        }

        public static bool TryParse(string s, out ulong result)
        {
            return TryParse(s, NumberStyles.Integer, null, out result);
        }

        public static bool TryParse(string s, IFormatProvider provider, out ulong result)
        {
            return TryParse(s, NumberStyles.Integer, provider, out result);
        }

        public static bool TryParse(string s, NumberStyles style, IFormatProvider provider, out ulong result)
        {
            NumberFormatInfo.ValidateParseStyleInteger(style);

            if (s is null)
            {
                result = 0;
                return false;
            }
            return TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out result) == Number.ParsingStatus.OK;
        }

        private static Number.ParsingStatus TryParseCore(string s, NumberStyles style, NumberFormatInfo info, out ulong result)
        {
            result = 0;
            Number.ParsingStatus status = Number.TryParseInteger(s, style, info, 20, 64, false, out ulong magnitude, out bool isNegative);
            if (status != Number.ParsingStatus.OK)
            {
                return status;
            }

            if (isNegative || magnitude > 18446744073709551615ul)
            {
                return Number.ParsingStatus.Overflow;
            }
            result = (ulong)magnitude;
            return Number.ParsingStatus.OK;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.UInt64;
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
            return Convert.ToInt64(this);
        }

        ulong IConvertible.ToUInt64(IFormatProvider provider)
        {
            return this;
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
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "UInt64", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
