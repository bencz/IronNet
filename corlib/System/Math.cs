// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Math.cs
// (adapted for IronNet: the transcendental functions run in the C library; no decimal overloads yet).

using System.Runtime.CompilerServices;

namespace System
{
    public static class Math
    {
        public const double E = 2.7182818284590452354;
        public const double PI = 3.14159265358979323846;

        private const int MaxRoundingDigits = 15;
        private const double DoubleRoundLimit = 1e16d;

        private static readonly double[] s_roundPower10Double = { 1E0, 1E1, 1E2, 1E3, 1E4, 1E5, 1E6, 1E7, 1E8, 1E9, 1E10, 1E11, 1E12, 1E13, 1E14, 1E15 };

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Sin(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Cos(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Tan(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Asin(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Acos(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Atan(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Sinh(double value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Cosh(double value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Tanh(double value);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Sqrt(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Log(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Log10(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Exp(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Floor(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Ceiling(double a);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Truncate(double d);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Atan2(double y, double x);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Pow(double x, double y);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Abs(double value);

        // Rounds to the nearest integer, ties to even.
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern double Round(double a);

        public static int Abs(int value)
        {
            if (value < 0)
            {
                value = -value;
                if (value < 0)
                {
                    throw new OverflowException(SR.Overflow_NegateTwosCompNum);
                }
            }
            return value;
        }

        public static sbyte Abs(sbyte value)
        {
            if (value < 0)
            {
                value = (sbyte)(-value);
                if (value < 0)
                {
                    throw new OverflowException(SR.Overflow_NegateTwosCompNum);
                }
            }
            return value;
        }

        public static short Abs(short value)
        {
            if (value < 0)
            {
                value = (short)(-value);
                if (value < 0)
                {
                    throw new OverflowException(SR.Overflow_NegateTwosCompNum);
                }
            }
            return value;
        }

        public static long Abs(long value)
        {
            if (value < 0)
            {
                value = (long)(-value);
                if (value < 0)
                {
                    throw new OverflowException(SR.Overflow_NegateTwosCompNum);
                }
            }
            return value;
        }

        public static decimal Abs(decimal value)
        {
            return decimal.Abs(value);
        }

        public static decimal Ceiling(decimal d)
        {
            return decimal.Ceiling(d);
        }

        public static decimal Floor(decimal d)
        {
            return decimal.Floor(d);
        }

        public static decimal Max(decimal val1, decimal val2)
        {
            return decimal.Compare(val1, val2) >= 0 ? val1 : val2;
        }

        public static decimal Min(decimal val1, decimal val2)
        {
            return decimal.Compare(val1, val2) < 0 ? val1 : val2;
        }

        public static decimal Round(decimal d)
        {
            return decimal.Round(d, 0);
        }

        public static decimal Round(decimal d, int decimals)
        {
            return decimal.Round(d, decimals);
        }

        public static decimal Round(decimal d, MidpointRounding mode)
        {
            return decimal.Round(d, 0, mode);
        }

        public static decimal Round(decimal d, int decimals, MidpointRounding mode)
        {
            return decimal.Round(d, decimals, mode);
        }

        public static int Sign(decimal value)
        {
            return decimal.Sign(value);
        }

        public static decimal Truncate(decimal d)
        {
            return decimal.Truncate(d);
        }

        public static float Abs(float value)
        {
            return (float)Abs((double)value);
        }

        public static byte Max(byte val1, byte val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static byte Min(byte val1, byte val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static sbyte Max(sbyte val1, sbyte val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static sbyte Min(sbyte val1, sbyte val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static short Max(short val1, short val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static short Min(short val1, short val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static ushort Max(ushort val1, ushort val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static ushort Min(ushort val1, ushort val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static int Max(int val1, int val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static int Min(int val1, int val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static uint Max(uint val1, uint val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static uint Min(uint val1, uint val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static long Max(long val1, long val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static long Min(long val1, long val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static ulong Max(ulong val1, ulong val2)
        {
            return (val1 >= val2) ? val1 : val2;
        }

        public static ulong Min(ulong val1, ulong val2)
        {
            return (val1 <= val2) ? val1 : val2;
        }

        public static int Sign(sbyte value)
        {
            return value < 0 ? -1 : value > 0 ? 1 : 0;
        }

        public static int Sign(short value)
        {
            return value < 0 ? -1 : value > 0 ? 1 : 0;
        }

        public static int Sign(int value)
        {
            return value < 0 ? -1 : value > 0 ? 1 : 0;
        }

        public static int Sign(long value)
        {
            return value < 0 ? -1 : value > 0 ? 1 : 0;
        }

        // NaN propagates; between +0 and -0, Max is +0 and Min is -0.
        public static double Max(double val1, double val2)
        {
            if (val1 != val2)
            {
                if (!double.IsNaN(val1))
                {
                    return val2 < val1 ? val1 : val2;
                }

                return val1;
            }

            return double.IsNegative(val2) ? val1 : val2;
        }

        public static double Min(double val1, double val2)
        {
            if (val1 != val2)
            {
                if (!double.IsNaN(val1))
                {
                    return val1 < val2 ? val1 : val2;
                }

                return val1;
            }

            return double.IsNegative(val1) ? val1 : val2;
        }

        public static int Sign(double value)
        {
            if (value < 0)
            {
                return -1;
            }
            else if (value > 0)
            {
                return 1;
            }
            else if (value == 0)
            {
                return 0;
            }

            throw new ArithmeticException(SR.Arithmetic_NaN);
        }

        // NaN propagates; between +0 and -0, Max is +0 and Min is -0.
        public static float Max(float val1, float val2)
        {
            if (val1 != val2)
            {
                if (!float.IsNaN(val1))
                {
                    return val2 < val1 ? val1 : val2;
                }

                return val1;
            }

            return float.IsNegative(val2) ? val1 : val2;
        }

        public static float Min(float val1, float val2)
        {
            if (val1 != val2)
            {
                if (!float.IsNaN(val1))
                {
                    return val1 < val2 ? val1 : val2;
                }

                return val1;
            }

            return float.IsNegative(val1) ? val1 : val2;
        }

        public static int Sign(float value)
        {
            if (value < 0)
            {
                return -1;
            }
            else if (value > 0)
            {
                return 1;
            }
            else if (value == 0)
            {
                return 0;
            }

            throw new ArithmeticException(SR.Arithmetic_NaN);
        }

        public static double Log(double a, double newBase)
        {
            if (double.IsNaN(a))
            {
                return a;
            }

            if (double.IsNaN(newBase))
            {
                return newBase;
            }

            if (newBase == 1)
            {
                return double.NaN;
            }

            if ((a != 1) && ((newBase == 0) || double.IsPositiveInfinity(newBase)))
            {
                return double.NaN;
            }

            return Log(a) / Log(newBase);
        }

        public static double IEEERemainder(double x, double y)
        {
            if (double.IsNaN(x))
            {
                return x;
            }

            if (double.IsNaN(y))
            {
                return y;
            }

            double regularMod = x % y;

            if (double.IsNaN(regularMod))
            {
                return double.NaN;
            }

            if ((regularMod == 0) && double.IsNegative(x))
            {
                return double.NegativeZero;
            }

            double alternativeResult = regularMod - (Abs(y) * Sign(x));

            if (Abs(alternativeResult) == Abs(regularMod))
            {
                double divisionResult = x / y;
                double roundedResult = Round(divisionResult);

                return Abs(roundedResult) > Abs(divisionResult) ? alternativeResult : regularMod;
            }

            return Abs(alternativeResult) < Abs(regularMod) ? alternativeResult : regularMod;
        }

        public static double Round(double value, int digits)
        {
            return Round(value, digits, MidpointRounding.ToEven);
        }

        public static double Round(double value, MidpointRounding mode)
        {
            switch (mode)
            {
                case MidpointRounding.AwayFromZero:
                    // 0.49999999999999994 is the largest double below 0.5: adding it never crosses a midpoint.
                    return Truncate(value + CopySign(0.49999999999999994, value));

                case MidpointRounding.ToEven:
                    return Round(value);

                case MidpointRounding.ToZero:
                    return Truncate(value);

                case MidpointRounding.ToNegativeInfinity:
                    return Floor(value);

                case MidpointRounding.ToPositiveInfinity:
                    return Ceiling(value);

                default:
                    throw new ArgumentException(SR.Format(SR.Argument_InvalidEnumValue, mode, nameof(MidpointRounding)), nameof(mode));
            }
        }

        public static double Round(double value, int digits, MidpointRounding mode)
        {
            if ((uint)digits > MaxRoundingDigits)
            {
                throw new ArgumentOutOfRangeException(nameof(digits), SR.ArgumentOutOfRange_RoundingDigits);
            }

            if (Abs(value) < DoubleRoundLimit)
            {
                double power10 = s_roundPower10Double[digits];
                value = Round(value * power10, mode) / power10;
            }

            return value;
        }

        public static unsafe double CopySign(double x, double y)
        {
            ulong xbits = *(ulong*)&x;
            ulong ybits = *(ulong*)&y;
            ulong result = (xbits & ~0x8000000000000000ul) | (ybits & 0x8000000000000000ul);
            return *(double*)&result;
        }

        public static long BigMul(int a, int b)
        {
            return ((long)a) * b;
        }

        public static int DivRem(int a, int b, out int result)
        {
            int div = a / b;
            result = a - (div * b);
            return div;
        }

        public static long DivRem(long a, long b, out long result)
        {
            long div = a / b;
            result = a - (div * b);
            return div;
        }
    }
}
