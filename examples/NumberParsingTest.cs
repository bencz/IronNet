using System;
using System.Globalization;

// Numeric parsing against .NET: styles, white space, signs, overflow and format errors, special values; equality,
// hashing and comparison of the primitives.
class NumberParsingTest
{
    static void Try(string label, Func<object> action)
    {
        try
        {
            object result = action();
            Console.WriteLine(label + ": " + (result is IFormattable f ? f.ToString(null, CultureInfo.InvariantCulture) : result));
        }
        catch (Exception e)
        {
            Console.WriteLine(label + ": " + e.GetType().FullName + ": " + e.Message);
        }
    }

    static void Main()
    {
        CultureInfo ci = CultureInfo.InvariantCulture;
        string[] ints = { "0", "42", " 12 ", "+5", "-7", "", "-", "99999999999", "2147483647", "2147483648", "-2147483648", "-2147483649", "1,234", "1.0", "12x", "0x10", "\u0000", "007", " - 3", "(5)" };
        foreach (string s in ints)
        {
            Try("int.Parse(\"" + s + "\")", () => int.Parse(s, ci));
            bool ok = int.TryParse(s, NumberStyles.Integer, ci, out int v);
            Console.WriteLine("  TryParse=" + ok + " " + v);
        }
        Try("int.Parse(null)", () => int.Parse(null));
        Try("int thousands", () => int.Parse("1,234,567", NumberStyles.AllowThousands, ci));
        Try("int number 1.0", () => int.Parse("1.0", NumberStyles.Number, ci));
        Try("int number 1.5", () => int.Parse("1.5", NumberStyles.Number, ci));
        Try("int parens", () => int.Parse("(42)", NumberStyles.AllowParentheses, ci));
        Try("int hex FF", () => int.Parse("FF", NumberStyles.HexNumber, ci));
        Try("int hex FFFFFFFF", () => int.Parse("FFFFFFFF", NumberStyles.HexNumber, ci));
        Try("int hex 1FFFFFFFF", () => int.Parse("1FFFFFFFF", NumberStyles.HexNumber, ci));
        Try("int bad style", () => int.Parse("1", NumberStyles.HexNumber | NumberStyles.AllowDecimalPoint, ci));
        Try("int exponent", () => int.Parse("1e3", NumberStyles.Float, ci));
        Try("int trailing sign", () => int.Parse("5-", NumberStyles.AllowTrailingSign, ci));
        Try("byte 255", () => byte.Parse("255", ci));
        Try("byte 256", () => byte.Parse("256", ci));
        Try("byte -1", () => byte.Parse("-1", ci));
        Try("byte -0", () => byte.Parse("-0", ci));
        Try("sbyte -128", () => sbyte.Parse("-128", ci));
        Try("sbyte -129", () => sbyte.Parse("-129", ci));
        Try("sbyte hex 80", () => sbyte.Parse("80", NumberStyles.HexNumber, ci));
        Try("short 40000", () => short.Parse("40000", ci));
        Try("ushort 65535", () => ushort.Parse("65535", ci));
        Try("uint 4294967295", () => uint.Parse("4294967295", ci));
        Try("uint -1", () => uint.Parse("-1", ci));
        Try("long min", () => long.Parse("-9223372036854775808", ci));
        Try("long over", () => long.Parse("9223372036854775808", ci));
        Try("ulong max", () => ulong.Parse("18446744073709551615", ci));
        Try("ulong over", () => ulong.Parse("18446744073709551616", ci));
        Try("ulong hex", () => ulong.Parse("ffffffffffffffff", NumberStyles.HexNumber, ci));

        string[] doubles = { "0", "1.5", "-0", "1e10", "1E-5", ".5", "5.", "1,234.5", "  3.25  ", "1e400", "-1e400", "1e-400", "NaN", "nan", "Infinity", "-Infinity", "+Infinity", "∞", "0.1", "123456789012345678901234567890", "2.2250738585072014E-308", "4.9406564584124654E-324", "1.7976931348623157E+308", "abc", "", "1e", "0x10" };
        foreach (string s in doubles)
        {
            Try("double.Parse(\"" + s + "\")", () => double.Parse(s, ci).ToString("R", ci));
        }
        Try("float.Parse(3.4028235E+38)", () => float.Parse("3.4028235E+38", ci).ToString("R", ci));
        Try("float.Parse(0.1)", () => float.Parse("0.1", ci).ToString(ci));
        Try("float.Parse(1e39)", () => float.Parse("1e39", ci).ToString(ci));
        Try("double bad style", () => double.Parse("1", NumberStyles.HexNumber, ci));
        Try("double no exponent", () => double.Parse("1e5", NumberStyles.AllowDecimalPoint, ci));
        Try("bool True", () => bool.Parse(" True "));
        Try("bool false", () => bool.Parse("false\0"));
        Try("bool bad", () => bool.Parse("yes"));
        Try("char parse", () => char.Parse("x"));
        double nan = double.NaN;
        double otherNan = double.NaN;
        Console.WriteLine(1.5.Equals(1.5) + " " + double.NaN.Equals(double.NaN) + " " + (nan == otherNan) + " " + 0.0.Equals(-0.0) + " " + double.NaN.CompareTo(1.0) + " " + 1.0.CompareTo(double.NaN) + " " + double.NaN.CompareTo(double.NaN));
        Console.WriteLine(5.GetHashCode() + " " + (-1L).GetHashCode() + " " + ((short)-2).GetHashCode() + " " + 'A'.GetHashCode() + " " + true.GetHashCode() + " " + 1.0.GetHashCode() + " " + 0.0.GetHashCode() + " " + (-0.0).GetHashCode() + " " + 1.5f.GetHashCode() + " " + ((byte)200).CompareTo((byte)10) + " " + ((sbyte)-5).CompareTo((sbyte)5));
        Console.WriteLine(((object)5).Equals(5) + " " + ((object)5).Equals(5L) + " " + 5.Equals((object)(short)5) + " " + (3.0f).Equals((object)3.0));
        Console.WriteLine(int.MaxValue.ToString(ci) + " " + (-5).ToString("D3", ci) + " " + 255.ToString("x", ci) + " " + 1e21.ToString(ci) + " " + 1e-7.ToString(ci) + " " + 123.456f.ToString(ci) + " " + double.PositiveInfinity.ToString(ci) + " " + float.NaN.ToString(ci));
        Try("bad format", () => 5.ToString("Q", ci));
        Try("bad double format", () => 5.0.ToString("Z2", ci));
        IFormattable boxed = 42;
        Console.WriteLine(boxed.ToString("X4", ci) + " " + string.Format(ci, "{0:N2}|{1:E1}|{2,6:F1}|{3:P0}|{4:x}", 1234.5, 0.000123, 3.14159, 0.25, 48879));
    }
}
