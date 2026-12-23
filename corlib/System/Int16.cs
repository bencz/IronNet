// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Int16.cs
// (adapted for IronNet: the generic-math interfaces are not implemented; parsing goes through Number.TryParseInteger).

using System.Globalization;

namespace System
{
    public struct Int16 : IComparable, IConvertible, IFormattable, IComparable<short>, IEquatable<short>
    {
        public const short MaxValue = 32767;
        public const short MinValue = -32768;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is short))
            {
                throw new ArgumentException(SR.Arg_MustBeInt16);
            }

            return CompareTo((short)value);
        }

        public int CompareTo(short value)
        {
            return this - value;
        }

        public override bool Equals(object obj)
        {
            if (!(obj is short))
            {
                return false;
            }
            return this == (short)obj;
        }

        public bool Equals(short obj)
        {
            return this == obj;
        }

        public override int GetHashCode()
        {
            return this;
        }

        public override string ToString()
        {
            return Number.Int32ToDecStr(this);
        }

        public string ToString(string format)
        {
            return ToString(format, null);
        }

        public string ToString(IFormatProvider provider)
        {
            return Number.FormatInt32(this, 0, null, provider);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return Number.FormatInt32(this, 0x0000FFFF, format, provider);
        }

        public static short Parse(string s)
        {
            return Parse(s, NumberStyles.Integer, null);
        }

        public static short Parse(string s, NumberStyles style)
        {
            return Parse(s, style, null);
        }

        public static short Parse(string s, IFormatProvider provider)
        {
            return Parse(s, NumberStyles.Integer, provider);
        }

        public static short Parse(string s, NumberStyles style, IFormatProvider provider)
        {
            ArgumentNullException.ThrowIfNull(s);
            NumberFormatInfo.ValidateParseStyleInteger(style);

            Number.ParsingStatus status = TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out short result);
            if (status == Number.ParsingStatus.Failed)
            {
                Number.ThrowFormatException(s);
            }
            if (status == Number.ParsingStatus.Overflow)
            {
                throw new OverflowException(SR.Overflow_Int16);
            }
            return result;
        }

        public static bool TryParse(string s, out short result)
        {
            return TryParse(s, NumberStyles.Integer, null, out result);
        }

        public static bool TryParse(string s, IFormatProvider provider, out short result)
        {
            return TryParse(s, NumberStyles.Integer, provider, out result);
        }

        public static bool TryParse(string s, NumberStyles style, IFormatProvider provider, out short result)
        {
            NumberFormatInfo.ValidateParseStyleInteger(style);

            if (s is null)
            {
                result = 0;
                return false;
            }
            return TryParseCore(s, style, NumberFormatInfo.GetInstance(provider), out result) == Number.ParsingStatus.OK;
        }

        private static Number.ParsingStatus TryParseCore(string s, NumberStyles style, NumberFormatInfo info, out short result)
        {
            result = 0;
            Number.ParsingStatus status = Number.TryParseInteger(s, style, info, 5, 16, true, out ulong magnitude, out bool isNegative);
            if (status != Number.ParsingStatus.OK)
            {
                return status;
            }

            if (isNegative)
            {
                if (magnitude > 0x8000ul)
                {
                    return Number.ParsingStatus.Overflow;
                }
                result = (short)(0 - (long)magnitude);
                return Number.ParsingStatus.OK;
            }
            if (magnitude > 0x7FFFul && (style & (NumberStyles.AllowHexSpecifier | NumberStyles.AllowBinarySpecifier)) == 0)
            {
                return Number.ParsingStatus.Overflow;
            }
            result = unchecked((short)magnitude);
            return Number.ParsingStatus.OK;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Int16;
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
            return this;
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
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Int16", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
