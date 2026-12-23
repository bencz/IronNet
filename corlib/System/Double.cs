// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Double.cs
// (adapted for IronNet: the generic-math interfaces are not implemented; formatting and parsing go through Number).

using System.Globalization;

namespace System
{
    public struct Double : IComparable, IConvertible, IFormattable, IComparable<double>, IEquatable<double>
    {
        public const double MinValue = -1.7976931348623157E+308;
        public const double MaxValue = 1.7976931348623157E+308;
        public const double Epsilon = 4.9406564584124654E-324;
        public const double NegativeInfinity = (double)-1.0 / (double)(0.0);
        public const double PositiveInfinity = (double)1.0 / (double)(0.0);
        public const double NaN = (double)0.0 / (double)0.0;
        public const double NegativeZero = -0.0;

        private const ulong PositiveInfinityBits = 0x7FF0000000000000ul;
        private const ulong SmallestNormalBits = 0x0010000000000000ul;
        private const ulong MaxTrailingSignificand = 0x000FFFFFFFFFFFFFul;

        private static unsafe ulong ToBits(double value)
        {
            return *(ulong*)&value;
        }

        public static bool IsFinite(double f)
        {
            return (~ToBits(f) & PositiveInfinityBits) != 0;
        }

        public static bool IsInfinity(double f)
        {
            return (ToBits(f) & ~SignMask) == PositiveInfinityBits;
        }

        public static bool IsNaN(double f)
        {
            return (ToBits(f) & ~SignMask) > PositiveInfinityBits;
        }

        public static bool IsNegative(double f)
        {
            return (ToBits(f) & SignMask) != 0;
        }

        public static bool IsNegativeInfinity(double f)
        {
            return f == NegativeInfinity;
        }

        public static bool IsNormal(double f)
        {
            ulong bits = ToBits(f) & ~SignMask;
            return (bits - SmallestNormalBits) < (PositiveInfinityBits - SmallestNormalBits);
        }

        public static bool IsPositiveInfinity(double f)
        {
            return f == PositiveInfinity;
        }

        public static bool IsSubnormal(double f)
        {
            ulong bits = ToBits(f) & ~SignMask;
            return (bits - 1) < MaxTrailingSignificand;
        }

        private const ulong SignMask = 0x8000000000000000ul;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }

            if (value is double f)
            {
                return CompareTo(f);
            }

            throw new ArgumentException(SR.Arg_MustBeDouble);
        }

        // NaN sorts before every other value, and equal to NaN.
        public int CompareTo(double value)
        {
            if (this < value)
            {
                return -1;
            }

            if (this > value)
            {
                return 1;
            }

            if (this == value)
            {
                return 0;
            }

            if (IsNaN(this))
            {
                return IsNaN(value) ? 0 : -1;
            }

            return 1;
        }

        public static bool operator ==(double left, double right)
        {
            return left == right;
        }

        public static bool operator !=(double left, double right)
        {
            return left != right;
        }

        public static bool operator <(double left, double right)
        {
            return left < right;
        }

        public static bool operator >(double left, double right)
        {
            return left > right;
        }

        public static bool operator <=(double left, double right)
        {
            return left <= right;
        }

        public static bool operator >=(double left, double right)
        {
            return left >= right;
        }

        // Unlike ==, Equals treats NaN as equal to itself.
        public override bool Equals(object obj)
        {
            return obj is double other && Equals(other);
        }

        public bool Equals(double obj)
        {
            if (this == obj)
            {
                return true;
            }

            return IsNaN(obj) && IsNaN(this);
        }

        public override int GetHashCode()
        {
            ulong bits = ToBits(this);
            if (IsNaN(this) || this == 0)
            {
                // Every NaN and both zeros hash alike.
                bits &= PositiveInfinityBits;
            }
            return unchecked((int)bits) ^ ((int)(bits >> 32));
        }

        public override string ToString()
        {
            return Number.FormatDouble(this, null, NumberFormatInfo.CurrentInfo);
        }

        public string ToString(IFormatProvider provider)
        {
            return Number.FormatDouble(this, null, NumberFormatInfo.GetInstance(provider));
        }

        public string ToString(string format)
        {
            return Number.FormatDouble(this, format, NumberFormatInfo.CurrentInfo);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return Number.FormatDouble(this, format, NumberFormatInfo.GetInstance(provider));
        }

        public static double Parse(string s)
        {
            return Parse(s, NumberStyles.Float | NumberStyles.AllowThousands, null);
        }

        public static double Parse(string s, NumberStyles style)
        {
            return Parse(s, style, null);
        }

        public static double Parse(string s, IFormatProvider provider)
        {
            return Parse(s, NumberStyles.Float | NumberStyles.AllowThousands, provider);
        }

        public static double Parse(string s, NumberStyles style, IFormatProvider provider)
        {
            ArgumentNullException.ThrowIfNull(s);
            NumberFormatInfo.ValidateParseStyleFloatingPoint(style);

            if (!Number.TryParseFloat(s, style, NumberFormatInfo.GetInstance(provider), false, out double result))
            {
                Number.ThrowFormatException(s);
            }
            return (double)result;
        }

        public static bool TryParse(string s, out double result)
        {
            return TryParse(s, NumberStyles.Float | NumberStyles.AllowThousands, null, out result);
        }

        public static bool TryParse(string s, IFormatProvider provider, out double result)
        {
            return TryParse(s, NumberStyles.Float | NumberStyles.AllowThousands, provider, out result);
        }

        public static bool TryParse(string s, NumberStyles style, IFormatProvider provider, out double result)
        {
            NumberFormatInfo.ValidateParseStyleFloatingPoint(style);

            if (s == null)
            {
                result = 0;
                return false;
            }

            bool success = Number.TryParseFloat(s, style, NumberFormatInfo.GetInstance(provider), false, out double value);
            result = success ? (double)value : 0;
            return success;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Double;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            return Convert.ToBoolean(this);
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Double", "Char"));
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
            return this;
        }

        decimal IConvertible.ToDecimal(IFormatProvider provider)
        {
            return Convert.ToDecimal(this);
        }

        DateTime IConvertible.ToDateTime(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Double", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
