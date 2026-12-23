using System;

// The argument checks of DateTime, TimeSpan and DateTimeOffset against .NET: the exception type, message and parameter
// name of out-of-range arithmetic, invalid dates and times, ticks and kinds, NaN and overflowing TimeSpan values, and
// offsets that are not whole minutes, exceed 14 hours, do not match the DateTime's kind or leave the UTC range; and
// the ticks the Add methods produce for fractions (whole units, then the fraction truncated to a tick).
class DateTimeErrorsTest
{
    static void T(string label, Func<object> f)
    {
        try
        {
            Console.WriteLine(label + " -> " + f());
        }
        catch (Exception e)
        {
            Console.WriteLine(label + " !! " + e.GetType().Name + ": " + e.Message + (e is ArgumentException a ? " [" + a.ParamName + "]" : ""));
        }
    }

    static void Main()
    {
        System.Globalization.CultureInfo.CurrentCulture = System.Globalization.CultureInfo.InvariantCulture;
        DateTime start = new DateTime(2000, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        Console.WriteLine(start.AddDays(1e-7).Ticks + " " + start.AddMilliseconds(0.5).Ticks + " " + start.AddMilliseconds(-0.00005).Ticks + " " + start.AddHours(-1.5).Ticks + " " +
                          start.AddSeconds(1.23456789).Ticks + " " + start.AddMinutes(1e-9).Ticks + " " + start.AddDays(0.1).Kind + " " + start.AddYears(-1999).AddMonths(11).AddDays(-30));
        Console.WriteLine(new DateTime(2024, 2, 29).AddYears(1) + " " + new DateTime(2024, 1, 31).AddMonths(1) + " " + new DateTime(2024, 3, 31).AddMonths(-13) + " " + new TimeSpan(1, 2, 3, 4, 5).Ticks + " " +
                          new TimeSpan(-1, 0, 0) + " " + TimeSpan.FromDays(1.5e-8).Ticks);
        T("max+1d", () => DateTime.MaxValue.AddDays(1));
        T("min-1t", () => DateTime.MinValue.AddTicks(-1));
        T("addmonths", () => DateTime.MaxValue.AddMonths(1));
        T("addmonths big", () => DateTime.Now.AddMonths(200000));
        T("addyears", () => DateTime.MaxValue.AddYears(1));
        T("addyears big", () => DateTime.Now.AddYears(20000));
        T("feb29", () => new DateTime(2023, 2, 29));
        T("month13", () => new DateTime(2023, 13, 1));
        T("year0", () => new DateTime(0, 1, 1));
        T("hour24", () => new DateTime(2023, 1, 1, 24, 0, 0));
        T("ms1000", () => new DateTime(2023, 1, 1, 0, 0, 0, 1000));
        T("ticks", () => new DateTime(-1));
        T("kind", () => new DateTime(0, (DateTimeKind)5));
        T("dim13", () => DateTime.DaysInMonth(2000, 13));
        T("dim y0", () => DateTime.DaysInMonth(0, 1));
        T("leap", () => DateTime.IsLeapYear(10000));
        T("dt sub", () => DateTime.MinValue - TimeSpan.FromDays(1));
        T("dt add", () => DateTime.MaxValue + TimeSpan.FromDays(1));
        T("addms huge", () => DateTime.Now.AddMilliseconds(1e20));
        T("ts ms nan", () => TimeSpan.FromMilliseconds(double.NaN));
        T("ts days inf", () => TimeSpan.FromDays(double.PositiveInfinity));
        T("ts sec big", () => TimeSpan.FromSeconds(1e15));
        T("ts neg", () => TimeSpan.MinValue.Negate());
        T("ts dur", () => TimeSpan.MinValue.Duration());
        T("ts unary", () => -TimeSpan.MinValue);
        T("ts add", () => TimeSpan.MaxValue.Add(TimeSpan.FromTicks(1)));
        T("ts sub", () => TimeSpan.MinValue.Subtract(TimeSpan.FromTicks(1)));
        T("ts ctor", () => new TimeSpan(int.MaxValue, int.MaxValue, int.MaxValue, int.MaxValue));
        T("dto offset", () => new DateTimeOffset(2024, 1, 1, 0, 0, 0, TimeSpan.FromHours(15)));
        T("dto offset sec", () => new DateTimeOffset(2024, 1, 1, 0, 0, 0, TimeSpan.FromSeconds(30)));
        T("dto range", () => new DateTimeOffset(1, 1, 1, 0, 0, 0, TimeSpan.FromHours(1)));
        T("dto utc mismatch", () => new DateTimeOffset(new DateTime(2024, 1, 1, 0, 0, 0, DateTimeKind.Utc), TimeSpan.FromHours(1)));
        T("dto local mismatch", () => new DateTimeOffset(new DateTime(2024, 1, 1, 0, 0, 0, DateTimeKind.Local), TimeSpan.FromHours(14)));
        T("dto add", () => DateTimeOffset.MaxValue.AddDays(1));
        T("dto range2", () => new DateTimeOffset(DateTime.MaxValue, TimeSpan.FromHours(-1)));
        T("dto toffset", () => DateTimeOffset.MinValue.ToOffset(TimeSpan.FromHours(-1)));
        T("dto fromunix", () => DateTimeOffset.FromUnixTimeSeconds(long.MaxValue));
        T("dto fromunixms", () => DateTimeOffset.FromUnixTimeMilliseconds(long.MinValue));
    }
}
