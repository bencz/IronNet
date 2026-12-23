using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;

// System.Decimal against .NET: arithmetic with scale handling, overflow and division by zero, rounding modes,
// conversions to and from the integer and floating-point types, GetBits and the int[] constructor, currency
// conversion, standard and custom formatting, parsing with styles, and the decimal overloads of Math, Console,
// TextWriter, StringBuilder and Enumerable.
class DecimalTest
{
    static decimal Big() => 3000000000m;

    static void Try(string name, Func<object> action)
    {
        try
        {
            Console.WriteLine(name + ": " + action());
        }
        catch (Exception e)
        {
            Console.WriteLine(name + ": " + e.GetType().Name + ": " + e.Message);
        }
    }

    static void Main()
    {
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        decimal a = 1.1m, b = 2.20m, max = decimal.MaxValue;
        Console.WriteLine((a + b) + " " + (a * b) + " " + (b / 3) + " " + (b % 0.3m) + " " + (a - b) + " " + (-a) + " " + (+b));
        Console.WriteLine(max + " " + decimal.MinValue + " " + (max / 7) + " " + (1m / 3m) + " " + (2m / 3m) + " " + (max / 3 * 2));
        Console.WriteLine(0.1m * 0.1m + " " + 1e-28m * 0.5m + " " + 1234567890123456789012345678m * 10m / 10m + " " + -0m + " " + 0.0m + " " + 100m / 1.000m);
        Console.WriteLine(decimal.Add(a, b) + " " + decimal.Subtract(a, b) + " " + decimal.Multiply(a, b) + " " + decimal.Divide(1, 8) + " " + decimal.Remainder(-7.5m, 2) + " " + decimal.Negate(5));
        decimal counter = 1.5m;
        counter++;
        counter--;
        counter--;
        Console.WriteLine(counter + " " + decimal.Zero + " " + decimal.One + " " + decimal.MinusOne);
        Try("overflow add", () => max + 1);
        Try("overflow mul", () => max * 1.1m);
        Try("divide by zero", () => a / 0);
        Try("remainder by zero", () => a % 0);

        Console.WriteLine(decimal.Round(2.5m) + " " + decimal.Round(3.5m) + " " + decimal.Round(-2.5m) + " " + decimal.Round(2.345m, 2) + " " + decimal.Round(2.345m, 2, MidpointRounding.AwayFromZero) + " " +
                          decimal.Round(2.5m, MidpointRounding.AwayFromZero) + " " + decimal.Round(-2.55m, 1, MidpointRounding.ToZero) + " " + decimal.Round(2.51m, 0, MidpointRounding.ToNegativeInfinity) + " " +
                          decimal.Round(2.41m, 0, MidpointRounding.ToPositiveInfinity) + " " + decimal.Round(1.2345m, 10));
        Console.WriteLine(decimal.Floor(-1.5m) + " " + decimal.Ceiling(-1.5m) + " " + decimal.Truncate(-1.99m) + " " + decimal.Floor(1.5m) + " " + decimal.Ceiling(1.0001m) + " " + decimal.Truncate(max));
        Try("round decimals 29", () => decimal.Round(1m, 29));
        Try("round mode", () => decimal.Round(1m, 1, (MidpointRounding)9));

        Console.WriteLine(string.Join(",", decimal.GetBits(-123.4500m)) + " " + string.Join(",", decimal.GetBits(max)) + " " + new decimal(new int[] { 1, 2, 3, unchecked((int)0x80030000) }) + " " + new decimal(5, 6, 7, true, 10));
        Try("bad bits", () => new decimal(new int[] { 1, 2, 3, 0x1D0000 }));
        Try("short bits", () => new decimal(new int[] { 1, 2, 3 }));
        Try("null bits", () => new decimal(null));
        Try("scale 29", () => new decimal(1, 0, 0, false, 29));

        Console.WriteLine(((double)1.1m).ToString("R") + " " + ((float)1.1m).ToString("R") + " " + new decimal(0.1) + " " + new decimal(1e-30) + " " + new decimal(123456789.123456789f) + " " + new decimal(double.Epsilon) + " " +
                          new decimal(1.0 / 3.0) + " " + new decimal(2.5e20) + " " + new decimal(-7.9e28) + " " + decimal.ToDouble(max).ToString("R") + " " + decimal.ToSingle(1m / 3m).ToString("R"));
        Try("from NaN", () => new decimal(double.NaN));
        Try("from huge", () => new decimal(1e29));
        Try("from huge float", () => new decimal(float.MaxValue));
        Console.WriteLine((int)12.9m + " " + (long)-12.9m + " " + (byte)255.9m + " " + (sbyte)-128.9m + " " + (short)-32768m + " " + (ushort)65535.9m + " " + (uint)4294967295m + " " + (ulong)18446744073709551615m + " " + (char)65.7m + " " + (int)-0.9m);
        Console.WriteLine(decimal.ToInt32(-1.5m) + " " + decimal.ToInt64(1e18m) + " " + decimal.ToByte(1.9m) + " " + decimal.ToSByte(-1.9m) + " " + decimal.ToInt16(300.5m) + " " + decimal.ToUInt16(1m) + " " + decimal.ToUInt32(-0.5m) + " " + decimal.ToUInt64(0m));
        Try("to int", () => (int)Big());
        Try("to byte", () => (byte)(Big() / 3000000000m * 256m));
        Try("to sbyte", () => (sbyte)(Big() / 3000000000m * 128m));
        Try("to short", () => decimal.ToInt16(Big()));
        Try("to ushort", () => decimal.ToUInt16(-Big()));
        Try("to uint", () => decimal.ToUInt32(-Big()));
        Try("to long", () => decimal.ToInt64(max));
        Try("to ulong", () => decimal.ToUInt64(-1m));
        Try("to char", () => (char)(-Big() / Big()));
        Console.WriteLine(decimal.ToOACurrency(12.34567m) + " " + decimal.ToOACurrency(-0.00005m) + " " + decimal.FromOACurrency(129900) + " " + decimal.FromOACurrency(0) + " " + decimal.FromOACurrency(long.MinValue));
        Try("currency overflow", () => decimal.ToOACurrency(max));

        Console.WriteLine((1.10m == 1.1m) + " " + 1.10m.Equals(1.1m) + " " + 1.10m.Equals((object)1.1m) + " " + 1.1m.Equals((object)1.1) + " " + decimal.Equals(2m, 2.000m) + " " + (1.10m.GetHashCode() == 1.1m.GetHashCode()) + " " +
                          1.1m.CompareTo(1.10001m) + " " + decimal.Compare(-1m, -2m) + " " + 1m.CompareTo(null) + " " + (0m < -0m) + " " + (2m >= 2.0m) + " " + (2m != 2.0m));
        Try("compare object", () => 1m.CompareTo("x"));
        Console.WriteLine(new HashSet<decimal> { 1m, 1.0m, 1.00m, 2m }.Count + " " + new List<decimal> { 3m, 1.5m, 2m }.Max() + " " + Comparer<decimal>.Default.Compare(1m, 2m));

        CultureInfo inv = CultureInfo.InvariantCulture;
        foreach (decimal value in new[] { 1234.5678m, -0.000123m, 0m, 1e-28m, max, 100m, 0.5000m })
        {
            StringBuilder line = new StringBuilder();
            foreach (string f in new[] { "G", "G5", "F", "F2", "F0", "N", "N3", "C", "E", "e2", "P", "P0", "0.###", "#,##0.00", "00000", "#.##e+0", "R", "D" })
            {
                try
                {
                    line.Append(value.ToString(f, inv)).Append('|');
                }
                catch (FormatException)
                {
                    line.Append("FormatException|");
                }
            }
            Console.WriteLine(line);
        }
        Console.WriteLine(string.Format(inv, "{0} {0:C2} {1,10:F3}|{2:0.0;(0.0);zero}", 12.5m, -3.14159m, 0m) + " " + $"{-1.5m:0.0;(0.0)}");

        Console.WriteLine(decimal.Parse("1,234.5600", inv) + " " + decimal.Parse("-1e-5", NumberStyles.Float, inv) + " " + decimal.Parse("79228162514264337593543950335.4", inv) + " " + decimal.Parse("0.000000000000000000000000000049", inv) + " " +
                          decimal.Parse("0.00", inv) + " " + decimal.Parse(" (12.5) ", NumberStyles.Number | NumberStyles.AllowParentheses, inv) + " " + decimal.Parse("1.5E+3", NumberStyles.Float, inv) + " " + decimal.Parse("12345678901234567890.123456789012345", inv) + " " +
                          decimal.Parse("0.12345678901234567890123456785", inv) + " " + decimal.Parse("0.12345678901234567890123456795", inv) + " " + decimal.Parse("1e-40", NumberStyles.Float, inv) + " " + decimal.Parse("-0", inv) + " " + decimal.Parse("5"));
        Try("parse overflow", () => decimal.Parse("79228162514264337593543950336", inv));
        Try("parse exponent overflow", () => decimal.Parse("1e29", NumberStyles.Float, inv));
        Try("parse format", () => decimal.Parse("1.2.3", inv));
        Try("parse null", () => decimal.Parse(null));
        Try("parse hex", () => decimal.Parse("A", NumberStyles.HexNumber, inv));
        Try("parse exponent not allowed", () => decimal.Parse("1e5", inv));
        decimal result;
        Console.WriteLine(decimal.TryParse("abc", out result) + " " + result + " " + decimal.TryParse("12.5", NumberStyles.Number, inv, out result) + " " + result + " " + decimal.TryParse((string)null, out result) + " " +
                          decimal.TryParse("1e40", NumberStyles.Float, inv, out result) + " " + decimal.Parse("1", NumberStyles.Integer) + " " + decimal.Parse("3", inv) + " " + decimal.Parse("4", NumberStyles.Any));

        Console.WriteLine(Math.Abs(-2.5m) + " " + Math.Max(1.0m, 1m) + " " + Math.Min(-1m, 2m) + " " + Math.Round(2.5m) + " " + Math.Round(2.567m, 2) + " " + Math.Round(2.5m, MidpointRounding.AwayFromZero) + " " +
                          Math.Round(-2.567m, 1, MidpointRounding.AwayFromZero) + " " + Math.Sign(-0.1m) + " " + Math.Sign(0m) + " " + Math.Truncate(9.9m) + " " + Math.Floor(-0.1m) + " " + Math.Ceiling(0.1m));
        Console.Write(1.50m);
        Console.WriteLine(-2.25m);
        Console.Out.Write(3.000m);
        Console.Out.WriteLine(4.1m);
        Console.WriteLine(new StringBuilder("x").Append(5.5m).Insert(0, 6.60m).ToString());

        decimal[] values = { 1.5m, -2.25m, 10m, 0.125m };
        decimal?[] nullable = { 1.5m, null, -2.25m, null };
        Console.WriteLine(values.Sum() + " " + values.Min() + " " + values.Max() + " " + values.Average() + " " + nullable.Sum() + " " + nullable.Min() + " " + nullable.Max() + " " + nullable.Average());
        Console.WriteLine(values.Sum(v => v * 2) + " " + values.Min(v => -v) + " " + values.Max(v => -v) + " " + values.Average(v => v / 2) + " " + nullable.Sum(v => v) + " " + nullable.Min(v => v) + " " +
                          nullable.Max(v => v) + " " + nullable.Average(v => v) + " " + (new decimal?[0].Average() == null) + " " + new decimal?[] { null }.Sum() + " " + (new decimal?[] { null }.Max() == null));
        Try("empty average", () => new decimal[0].Average());
        Try("empty min", () => new decimal[0].Min());
        Try("sum overflow", () => new[] { max, max }.Sum());
        Try("null source", () => ((IEnumerable<decimal>)null).Sum());
    }
}
