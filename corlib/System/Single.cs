// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Single.cs
// (adapted for IronNet: the generic-math interfaces are not implemented; formatting and parsing go through Number).

using System.Globalization;

namespace System
{
    public struct Single : IComparable, IConvertible, IFormattable, IComparable<float>, IEquatable<float>
    {
        public const float MinValue = (float)-3.40282346638528859e+38;
        public const float MaxValue = (float)3.40282346638528859e+38;
        public const float Epsilon = (float)1.4e-45;
        public const float NegativeInfinity = (float)-1.0 / (float)0.0;
        public const float PositiveInfinity = (float)1.0 / (float)0.0;
        public const float NaN = (float)0.0 / (float)0.0;
        public const float NegativeZero = (float)-0.0;

        private const uint PositiveInfinityBits = 0x7F800000u;
        private const uint SmallestNormalBits = 0x00800000u;
        private const uint MaxTrailingSignificand = 0x007FFFFFu;

        private static unsafe uint ToBits(float value)
        {
            return *(uint*)&value;
        }

        public static bool IsFinite(float f)
        {
            return (~ToBits(f) & PositiveInfinityBits) != 0;
        }

        public static bool IsInfinity(float f)
        {
            return (ToBits(f) & ~SignMask) == PositiveInfinityBits;
        }

        public static bool IsNaN(float f)
        {
            return (ToBits(f) & ~SignMask) > PositiveInfinityBits;
        }

        public static bool IsNegative(float f)
        {
            return (ToBits(f) & SignMask) != 0;
        }

        public static bool IsNegativeInfinity(float f)
        {
            return f == NegativeInfinity;
        }

        public static bool IsNormal(float f)
        {
            uint bits = ToBits(f) & ~SignMask;
            return (bits - SmallestNormalBits) < (PositiveInfinityBits - SmallestNormalBits);
        }

        public static bool IsPositiveInfinity(float f)
        {
            return f == PositiveInfinity;
        }

        public static bool IsSubnormal(float f)
        {
            uint bits = ToBits(f) & ~SignMask;
            return (bits - 1) < MaxTrailingSignificand;
        }

        private const uint SignMask = 0x80000000u;

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }

            if (value is float f)
            {
                return CompareTo(f);
            }

            throw new ArgumentException(SR.Arg_MustBeSingle);
        }

        // NaN sorts before every other value, and equal to NaN.
        public int CompareTo(float value)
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

        public static bool operator ==(float left, float right)
        {
            return left == right;
        }

        public static bool operator !=(float left, float right)
        {
            return left != right;
        }

        public static bool operator <(float left, float right)
        {
            return left < right;
        }

        public static bool operator >(float left, float right)
        {
            return left > right;
        }

        public static bool operator <=(float left, float right)
        {
            return left <= right;
        }

        public static bool operator >=(float left, float right)
        {
            return left >= right;
        }

        // Unlike ==, Equals treats NaN as equal to itself.
        public override bool Equals(object obj)
        {
            return obj is float other && Equals(other);
        }

        public bool Equals(float obj)
        {
            if (this == obj)
            {
                return true;
            }

            return IsNaN(obj) && IsNaN(this);
        }

        public override int GetHashCode()
        {
            uint bits = ToBits(this);
            if (IsNaN(this) || this == 0)
            {
                // Every NaN and both zeros hash alike.
                bits &= PositiveInfinityBits;
            }
            return unchecked((int)bits);
        }

        public override string ToString()
        {
            return Number.FormatSingle(this, null, NumberFormatInfo.CurrentInfo);
        }

        public string ToString(IFormatProvider provider)
        {
            return Number.FormatSingle(this, null, NumberFormatInfo.GetInstance(provider));
        }

        public string ToString(string format)
        {
            return Number.FormatSingle(this, format, NumberFormatInfo.CurrentInfo);
        }

        public string ToString(string format, IFormatProvider provider)
        {
            return Number.FormatSingle(this, format, NumberFormatInfo.GetInstance(provider));
        }

        public static float Parse(string s)
        {
            return Parse(s, NumberStyles.Float | NumberStyles.AllowThousands, null);
        }

        public static float Parse(string s, NumberStyles style)
        {
            return Parse(s, style, null);
        }

        public static float Parse(string s, IFormatProvider provider)
        {
            return Parse(s, NumberStyles.Float | NumberStyles.AllowThousands, provider);
        }

        public static float Parse(string s, NumberStyles style, IFormatProvider provider)
        {
            ArgumentNullException.ThrowIfNull(s);
            NumberFormatInfo.ValidateParseStyleFloatingPoint(style);

            if (!Number.TryParseFloat(s, style, NumberFormatInfo.GetInstance(provider), true, out double result))
            {
                Number.ThrowFormatException(s);
            }
            return (float)result;
        }

        public static bool TryParse(string s, out float result)
        {
            return TryParse(s, NumberStyles.Float | NumberStyles.AllowThousands, null, out result);
        }

        public static bool TryParse(string s, IFormatProvider provider, out float result)
        {
            return TryParse(s, NumberStyles.Float | NumberStyles.AllowThousands, provider, out result);
        }

        public static bool TryParse(string s, NumberStyles style, IFormatProvider provider, out float result)
        {
            NumberFormatInfo.ValidateParseStyleFloatingPoint(style);

            if (s == null)
            {
                result = 0;
                return false;
            }

            bool success = Number.TryParseFloat(s, style, NumberFormatInfo.GetInstance(provider), true, out double value);
            result = success ? (float)value : 0;
            return success;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode()
        {
            return TypeCode.Single;
        }

        bool IConvertible.ToBoolean(IFormatProvider provider)
        {
            return Convert.ToBoolean(this);
        }

        char IConvertible.ToChar(IFormatProvider provider)
        {
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Single", "Char"));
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
            return this;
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
            throw new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, "Single", "DateTime"));
        }

        object IConvertible.ToType(Type type, IFormatProvider provider)
        {
            return Convert.DefaultToType((IConvertible)this, type, provider);
        }
    }
}
