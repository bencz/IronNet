using System;
using System.Globalization;

// DateTime, DateTimeOffset and TimeSpan formatting against .NET with the invariant culture: every standard format,
// the custom specifiers (fractions, 12-hour clock, designators, quotes, escapes, '%', eras, offsets), invalid formats,
// IFormattable through composite formatting, and the provider that is asked for a DateTimeFormatInfo. Local time zones
// are left out: the offset of a local or unspecified DateTime depends on the machine.
class DateTimeFormattingTest
{
    sealed class AskingProvider : IFormatProvider
    {
        public object GetFormat(Type formatType)
        {
            Console.WriteLine("asked for " + formatType.FullName);
            return null;
        }
    }

    static void Try(Func<string> format)
    {
        try
        {
            Console.WriteLine(format());
        }
        catch (FormatException e)
        {
            Console.WriteLine("FormatException: " + e.Message);
        }
    }

    static void Main()
    {
        CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;
        CultureInfo inv = CultureInfo.InvariantCulture;
        DateTime utc = new DateTime(2024, 1, 5, 13, 4, 5, DateTimeKind.Utc).AddTicks(1234567);
        DateTime morning = new DateTime(987, 11, 30, 0, 7, 9, 50);

        foreach (char f in "dDfFgGmMoOrRstTuyY")
        {
            Console.WriteLine(f + ": " + utc.ToString(f.ToString(), inv) + " | " + morning.ToString(f.ToString(), inv));
        }
        Console.WriteLine("default: " + utc.ToString() + " | " + morning.ToString(inv) + " | " + new DateTime(5000).ToString());
        Console.WriteLine("U: " + utc.ToString("U", inv));
        Console.WriteLine(utc.ToShortDateString() + " | " + utc.ToLongDateString() + " | " + utc.ToShortTimeString() + " | " + utc.ToLongTimeString());

        string[] custom =
        {
            "h hh H HH m mm s ss t tt", "f ff fff ffff fffff ffffff fffffff", "F FF FFF FFFF FFFFF FFFFFF FFFFFFF",
            "ss.FFF", "ss.FFFF'x'", "d dd ddd dddd ddddd", "M MM MMM MMMM MMMMM", "y yy yyy yyyy yyyyy yyyyyyy",
            "g gg", "'quoted: yyyy' \"dq\" \\d\\M", "%d", "%M/%y", "yyyy/MM/dd HH:mm", "hh:mm tt",
            "'esc \\' in quote'",
        };
        foreach (string format in custom)
        {
            Console.WriteLine(format + " => [" + utc.ToString(format, inv) + "] [" + morning.ToString(format, inv) + "]");
        }
        foreach (string format in new[] { "%K", "%z", "z zz zzz", "yyyy-MM-ddTHH:mm:ssK" })
        {
            Console.WriteLine(format + " => [" + utc.ToString(format, inv) + "]");
        }
        Console.WriteLine("unspecified K: [" + morning.ToString("%K", inv) + "]");
        Console.WriteLine(new DateTime(2024, 1, 5, 12, 0, 0, DateTimeKind.Utc).ToString("h t tt", inv) + " | " + new DateTime(2024, 1, 5, 0, 30, 0).ToString("h tt", inv));
        Console.WriteLine(new DateTime(2024, 3, 1, 9, 0, 0).AddTicks(5000000).ToString("ss.F|ss.FF|ss.f", inv));
        Console.WriteLine(new DateTime(2024, 3, 1, 9, 0, 0).ToString("ss.F|ss.FF|HH.FFF", inv));

        foreach (string bad in new[] { "'unclosed", "abc\\", "%", "%%", "ffffffff", "x", "q" })
        {
            Try(() => utc.ToString(bad, inv));
        }

        DateTimeOffset west = new DateTimeOffset(2024, 1, 5, 13, 4, 5, new TimeSpan(-5, -30, 0)).AddTicks(70);
        DateTimeOffset east = new DateTimeOffset(2023, 12, 31, 23, 59, 59, new TimeSpan(14, 0, 0));
        foreach (string f in new[] { "o", "r", "s", "u", "d", "G", "yyyy-MM-dd HH:mm:ss zzz", "%K", "z zz zzz", "F" })
        {
            Console.WriteLine("dto " + f + ": " + west.ToString(f, inv) + " | " + east.ToString(f, inv));
        }
        Console.WriteLine("dto default: " + west.ToString() + " | " + east.ToString(inv) + " | " + DateTimeOffset.MinValue.ToString(inv));
        Try(() => west.ToString("U", inv));

        TimeSpan[] spans =
        {
            TimeSpan.Zero, new TimeSpan(1, 2, 3), new TimeSpan(4, 5, 6, 7, 89), new TimeSpan(-1, -2, -3, -4, -5),
            new TimeSpan(1), TimeSpan.MaxValue, TimeSpan.MinValue, new TimeSpan(0, 10, 0, 0, 500),
        };
        foreach (TimeSpan span in spans)
        {
            Console.WriteLine(span + " | " + span.ToString("c") + " | " + span.ToString("g", inv) + " | " + span.ToString("G", inv) + " | " + span.ToString("t") + " | " + span.ToString(null));
        }
        string[] spanCustom = { "d\\.hh\\:mm\\:ss", "%d", "%h", "dddddddd", "hh':'mm", "ff\\ FF\\ fffffff\\ FFFFFFF", "'days:'d", "\"x\"s\\s" };
        foreach (string format in spanCustom)
        {
            Console.WriteLine(format + " => " + new TimeSpan(3, 4, 5, 6, 70).ToString(format, inv) + " | " + new TimeSpan(-3, -4, -5, -6).ToString(format));
        }
        foreach (string bad in new[] { "hh:mm", "hhh", "x", "'open", "\\", "%", "ffffffff", "ddddddddd" })
        {
            Try(() => new TimeSpan(1, 2, 3).ToString(bad));
        }

        Console.WriteLine(string.Format(inv, "{0:yyyy-MM-dd} {1:hh\\:mm} {2:zzz} {0,22:o}|{1,-12:c}|", utc, new TimeSpan(1, 2, 3), west));
        Console.WriteLine($"{utc:dddd} {new TimeSpan(-5, 0, 0):g} {east:r}");
        IFormattable formattable = utc;
        Console.WriteLine(formattable.ToString("yyyyMMdd", null) + " " + ((IFormattable)new TimeSpan(2, 0, 0)).ToString("G", inv));

        Console.WriteLine(utc.ToString("D", new AskingProvider()));
        Console.WriteLine(new TimeSpan(2, 0, 0).ToString("g", new AskingProvider()));
        Console.WriteLine(new TimeSpan(2, 0, 0).ToString("c", new AskingProvider()));
    }
}
