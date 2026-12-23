using System;
using System.Globalization;
// The Math overload families against .NET: each integer width keeps its type, the overflow of Abs, NaN and signed
// zeros in Max, Min and Sign, rounding with digits and midpoint modes, and the transcendental functions. Those follow
// the platform's C library on .NET as here, and C libraries differ in the last bit, so they print 15 digits.
class MathFamilyTest
{
    static void Show(string label, object value)
    {
        Console.WriteLine(label + " = " + (value is IFormattable f ? f.ToString("R", CultureInfo.InvariantCulture) : value) + " (" + value.GetType().Name + ")");
    }

    static void ShowTranscendental(string label, double value)
    {
        Console.WriteLine(label + " = " + value.ToString("G15", CultureInfo.InvariantCulture) + " (Double)");
    }

    static void Main()
    {
        Show("Abs(sbyte)", Math.Abs((sbyte)-5));
        Show("Abs(short)", Math.Abs((short)-5));
        Show("Abs(long)", Math.Abs(-5000000000L));
        Show("Abs(float)", Math.Abs(-2.5f));
        try { Math.Abs(int.MinValue); } catch (OverflowException e) { Console.WriteLine(e.Message); }
        try { Math.Abs(long.MinValue); } catch (OverflowException e) { Console.WriteLine(e.Message); }
        Show("Max(byte)", Math.Max((byte)3, (byte)200));
        Show("Min(ushort)", Math.Min((ushort)3, (ushort)200));
        Show("Max(ulong)", Math.Max(ulong.MaxValue, 1UL));
        Show("Min(uint)", Math.Min(uint.MaxValue, 1u));
        Show("Max(NaN)", Math.Max(double.NaN, 1.0));
        Show("Max(0,-0)", 1 / Math.Max(0.0, -0.0));
        Show("Min(0,-0)", 1 / Math.Min(0.0, -0.0));
        Show("Min(float NaN)", Math.Min(1f, float.NaN));
        Show("Sign(long)", Math.Sign(-7L));
        Show("Sign(-0.0)", Math.Sign(-0.0));
        try { Math.Sign(double.NaN); } catch (ArithmeticException e) { Console.WriteLine(e.Message); }
        Show("Round(2.5)", Math.Round(2.5));
        Show("Round(2.5, Away)", Math.Round(2.5, MidpointRounding.AwayFromZero));
        Show("Round(-2.5, Away)", Math.Round(-2.5, MidpointRounding.AwayFromZero));
        Show("Round(2.345, 2)", Math.Round(2.345, 2));
        Show("Round(2.345, 2, Away)", Math.Round(2.345, 2, MidpointRounding.AwayFromZero));
        Show("Round(1.5, ToZero)", Math.Round(1.5, MidpointRounding.ToZero));
        try { Math.Round(1.0, 16); } catch (ArgumentOutOfRangeException e) { Console.WriteLine(e.Message); }
        try { Math.Round(1.0, (MidpointRounding)9); } catch (ArgumentException e) { Console.WriteLine(e.Message); }
        Show("Truncate", Math.Truncate(-2.7));
        ShowTranscendental("Atan2", Math.Atan2(1, 1));
        ShowTranscendental("Asin", Math.Asin(0.5));
        ShowTranscendental("Acos", Math.Acos(0.5));
        ShowTranscendental("Atan", Math.Atan(1));
        ShowTranscendental("Sinh", Math.Sinh(1));
        ShowTranscendental("Cosh", Math.Cosh(1));
        ShowTranscendental("Tanh", Math.Tanh(1));
        ShowTranscendental("Log(8,2)", Math.Log(8, 2));
        Show("Log(1,0)", Math.Log(1, 0));
        Show("IEEERemainder", Math.IEEERemainder(3, 2));
        Show("IEEERemainder(-4,2)", Math.IEEERemainder(-4, 2));
        Show("BigMul", Math.BigMul(int.MaxValue, int.MaxValue));
        Show("DivRem", Math.DivRem(17, 5, out int rem) * 100 + rem);
        Show("DivRem(long)", Math.DivRem(-17L, 5L, out long lrem) * 100 + lrem);
        Show("E", Math.E);
        Show("PI", Math.PI);
    }
}
