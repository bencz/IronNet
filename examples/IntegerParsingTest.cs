using System;
using System.Globalization;

// Integer parsing in the styles of NumberStyles.Integer against .NET, for every integer type: white space (the six
// characters .NET accepts, and one it does not), signs of the invariant culture and of custom cultures (multi-character
// signs, a minus sign that also accepts a hyphen), leading zeros, trailing zero characters, the limits of each type,
// overflow past ulong, and a format error after an overflow, which takes precedence.
class IntegerParsingTest
{
    static string Run<T>(Func<T> parse)
    {
        try
        {
            return Convert.ToString(parse(), CultureInfo.InvariantCulture);
        }
        catch (Exception e)
        {
            return e.GetType().Name;
        }
    }

    static string Show(string s)
    {
        string result = "";
        foreach (char c in s)
        {
            result += c >= 0x20 && c < 0x7F ? c.ToString() : "\\u" + ((int)c).ToString("X4");
        }
        return "\"" + result + "\"";
    }

    static void All(string s, NumberStyles styles, IFormatProvider provider)
    {
        Console.WriteLine(Show(s) + " " + styles + ": " +
                          Run(() => sbyte.Parse(s, styles, provider)) + " " + Run(() => byte.Parse(s, styles, provider)) + " " +
                          Run(() => short.Parse(s, styles, provider)) + " " + Run(() => ushort.Parse(s, styles, provider)) + " " +
                          Run(() => int.Parse(s, styles, provider)) + " " + Run(() => uint.Parse(s, styles, provider)) + " " +
                          Run(() => long.Parse(s, styles, provider)) + " " + Run(() => ulong.Parse(s, styles, provider)) + " try " +
                          (int.TryParse(s, styles, provider, out int i) ? i.ToString() : "no") + " " +
                          (ulong.TryParse(s, styles, provider, out ulong u) ? u.ToString() : "no"));
    }

    static void Main()
    {
        CultureInfo invariant = CultureInfo.InvariantCulture;
        string[] samples =
        {
            "0", "7", "-0", "+0", "-00", "000000000000000000000000000000042", "-1", "+1", "127", "128", "-128", "-129", "255", "256",
            "32767", "32768", "-32768", "-32769", "65535", "65536", "2147483647", "2147483648", "-2147483648", "-2147483649",
            "4294967295", "4294967296", "9223372036854775807", "9223372036854775808", "-9223372036854775808",
            "-9223372036854775809", "18446744073709551615", "18446744073709551616", "99999999999999999999999",
            "99999999999999999999999x", "99999999999999999999999 ", "99999999999999999999999\0", "12\0\0", "12\0x", "12 \0",
            " \t\n\v\f\r12\r\n", " 12", "12 ", "", " ", "-", "+", "--1", "+-1", "- 1", "1 2", "1-", "١٢", "１",
        };
        foreach (string s in samples)
        {
            All(s, NumberStyles.Integer, invariant);
        }

        All(" 12", NumberStyles.None, invariant);
        All("12 ", NumberStyles.AllowLeadingWhite, invariant);
        All(" -12 ", NumberStyles.AllowTrailingWhite | NumberStyles.AllowLeadingSign, invariant);
        All(" -12", NumberStyles.AllowLeadingWhite | NumberStyles.AllowLeadingSign, invariant);
        All("-12", NumberStyles.None, invariant);

        NumberFormatInfo words = new NumberFormatInfo { PositiveSign = "pos", NegativeSign = "neg" };
        foreach (string s in new[] { "neg12", "pos12", "-12", "+12", "ne12", "neg", " neg 12", " neg12 ", "negneg1", "neg2147483648", "neg0" })
        {
            All(s, NumberStyles.Integer, words);
        }

        NumberFormatInfo minus = new NumberFormatInfo { NegativeSign = "−" };
        foreach (string s in new[] { "−12", "-12", "+12", "−" })
        {
            All(s, NumberStyles.Integer, minus);
        }

        NumberFormatInfo hyphenPlus = new NumberFormatInfo { PositiveSign = "-", NegativeSign = "+" };
        All("-5", NumberStyles.Integer, hyphenPlus);
        All("+5", NumberStyles.Integer, hyphenPlus);

        Console.WriteLine("default culture: " + int.Parse("-42") + " " + long.Parse(" 9000000000 ") + " " + ulong.Parse("+18446744073709551615"));
        Console.WriteLine("enum: " + Enum.Parse(typeof(DayOfWeek), "3") + " " + Enum.Parse(typeof(DayOfWeek), " -1") + " " + Run(() => Enum.Parse(typeof(DayOfWeek), "99999999999")));
    }
}
