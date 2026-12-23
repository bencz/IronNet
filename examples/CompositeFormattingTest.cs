using System;
using System.Globalization;
using System.Text;

// Composite and numeric formatting against .NET: format items with alignment and format strings, escaped braces and
// the format errors, custom formatters, null and IFormattable arguments, the standard numeric formats with precision
// on integers, doubles and decimals, negative zero, custom format sections, rounding of the digit buffer, and a culture
// with other separators and signs.
class CompositeFormattingTest
{
    sealed class Point : IFormattable
    {
        public int X = 3;
        public int Y = -4;
        public string ToString(string format, IFormatProvider provider) => "(" + X.ToString(format, provider) + ";" + Y.ToString(format, provider) + ")";
        public override string ToString() => "Point";
    }

    sealed class Upper : IFormatProvider, ICustomFormatter
    {
        public object GetFormat(Type formatType) => formatType == typeof(ICustomFormatter) ? this : null;
        public string Format(string format, object arg, IFormatProvider provider) => arg is string s ? s.ToUpperInvariant() : null;
    }

    static void Try(string label, Func<string> format)
    {
        string result;
        try
        {
            result = "[" + format() + "]";
        }
        catch (Exception e)
        {
            result = e.GetType().Name + ": " + e.Message;
        }
        Console.WriteLine(label + " " + result);
    }

    static void Main()
    {
        CultureInfo ci = CultureInfo.InvariantCulture;
        Try("plain", () => string.Format(ci, "no items"));
        Try("one", () => string.Format(ci, "{0}", 42));
        Try("two", () => string.Format(ci, "{0} and {1}", "a", 2.5));
        Try("repeat", () => string.Format(ci, "{1}{0}{1}", "x", "y"));
        Try("align", () => string.Format(ci, "|{0,6}|{0,-6}|{1,3}|{2,-1}|", 42, "abcd", "z"));
        Try("align format", () => string.Format(ci, "|{0,10:N2}|{0,-10:F1}|{1, 5 :X4}|", 1234.567, 255));
        Try("spaces", () => string.Format(ci, "{0 }|{0 ,4}|{0, 4}|{0,4 }", 7));
        Try("escapes", () => string.Format(ci, "{{0}} {{{0}}} }}{{", 5));
        Try("format with braces", () => string.Format(ci, "{0:#,##0;(#,##0)}", -1234));
        Try("null arg", () => string.Format(ci, "[{0}] [{1,3}]", null, null));
        Try("formattable", () => string.Format(ci, "{0} {0:D3}", new Point()));
        Try("custom formatter", () => string.Format(new Upper(), "{0} {1} {2:X}", "abc", 5, 255));
        Try("long index", () => string.Format(ci, "{10}", 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, "ten"));
        Try("missing index", () => string.Format(ci, "{1}", 0));
        Try("unclosed", () => string.Format(ci, "{0", 0));
        Try("unclosed format", () => string.Format(ci, "{0:N2", 0));
        Try("stray close", () => string.Format(ci, "a}b", 0));
        Try("bad index", () => string.Format(ci, "{x}", 0));
        Try("negative align", () => string.Format(ci, "{0,-}", 0));
        Try("brace in format", () => string.Format(ci, "{0:a{b}", 0));
        Try("null format", () => string.Format(ci, null, 0));
        Try("interpolation", () => $"{1.5} {-2,4} {255:X} {"s",-3}|");
        StringBuilder sb = new StringBuilder("start ");
        Try("AppendFormat", () => sb.AppendFormat(ci, "{0}-{1:P1}", 'c', 0.125).ToString());

        int[] ints = { 0, 7, -7, 1234567, int.MinValue, int.MaxValue };
        string[] intFormats = { "", "D", "D8", "N", "N0", "X", "x8", "C", "C0", "E2", "F3", "G", "G3", "P0", "R", "0000", "#,#", "0.00;(0.00);zero", "B" };
        foreach (int value in ints)
        {
            StringBuilder line = new StringBuilder(value.ToString(ci) + ":");
            foreach (string format in intFormats)
            {
                string text;
                try
                {
                    text = value.ToString(format, ci);
                }
                catch (FormatException)
                {
                    text = "FormatException";
                }
                line.Append(' ').Append(format).Append('=').Append(text);
            }
            Console.WriteLine(line);
        }

        Console.WriteLine("long: " + long.MinValue.ToString("N0", ci) + " " + ulong.MaxValue.ToString("E5", ci) + " " + (-1L).ToString("X", ci) + " " + ((short)-1).ToString("X", ci) + " " + ((sbyte)-1).ToString("x", ci));

        double[] doubles = { 0.0, -0.0, 1.5, -1.5, 2.675, 1.005, 0.000123456, 123456789.125, 1e21, 1e-7, double.NaN, double.PositiveInfinity, double.NegativeInfinity, -0.0001 };
        string[] doubleFormats = { "", "R", "G", "G3", "F", "F0", "F2", "N2", "E", "e3", "P", "C", "0.##", "#,##0.0", "0.0e+0", "00.00;-00.00;'zero'" };
        foreach (double value in doubles)
        {
            StringBuilder line = new StringBuilder(value.ToString("R", ci) + ":");
            foreach (string format in doubleFormats)
            {
                line.Append(' ').Append(format).Append('=').Append(value.ToString(format, ci));
            }
            Console.WriteLine(line);
        }

        decimal[] decimals = { 0m, -0.00m, 1.50m, -1234.5678m, 79228162514264337593543950335m, 0.0000000000000000000000000001m };
        foreach (decimal value in decimals)
        {
            Console.WriteLine("decimal " + value.ToString(ci) + ": " + value.ToString("F2", ci) + " " + value.ToString("N", ci) + " " + value.ToString("E3", ci) + " " + value.ToString("G5", ci) + " " + value.ToString("0.#", ci));
        }

        NumberFormatInfo custom = new NumberFormatInfo
        {
            NumberDecimalSeparator = ",", NumberGroupSeparator = " ", NegativeSign = "~", PositiveSign = "#", NumberGroupSizes = new[] { 3, 2 },
            CurrencySymbol = "EUR", CurrencyPositivePattern = 3, CurrencyNegativePattern = 8, PercentSymbol = "pct",
        };
        Console.WriteLine("custom: " + (-1234567.891).ToString("N2", custom) + " " + 1234567.ToString("N0", custom) + " " + (-42).ToString(custom) + " " +
                          (-5.5).ToString(custom) + " " + 1e20.ToString("E2", custom) + " " + (-12.5m).ToString("C", custom) + " " + 0.5.ToString("P", custom));
        Console.WriteLine("custom format: " + string.Format(custom, "{0} {1:N1} {2,8:F2}", -1, 1234.56, -0.5));
        Console.WriteLine("parse custom: " + int.Parse("~12", custom) + " " + double.Parse("~1 234,5", NumberStyles.Number, custom).ToString(ci));
    }
}
