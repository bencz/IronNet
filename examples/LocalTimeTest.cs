using System;

// Local time conversions against .NET. The machine's time zone is unknown, so the program prints only what holds in
// every zone: offsets in whole minutes, conversions that round-trip (away from transitions for Unspecified times, and
// everywhere for local times converted from UTC), the treatment of each DateTimeKind, and the consistency of Now, UtcNow
// and DateTimeOffset.Now. (Exact offsets were compared with .NET by
// hand under several TZ settings; see docs/review/managed-corlib.md.)
class LocalTimeTest
{
    static void Main()
    {
        DateTime utcNow = DateTime.UtcNow;
        DateTime now = DateTime.Now;
        DateTimeOffset offsetNow = DateTimeOffset.Now;
        Console.WriteLine(now.Kind + " " + utcNow.Kind + " " + DateTime.Today.Kind + " " + (DateTime.Today == DateTime.Today.Date));
        Console.WriteLine(Math.Abs((now - utcNow - offsetNow.Offset).TotalSeconds) < 5);
        Console.WriteLine(offsetNow.Offset.Ticks % TimeSpan.TicksPerMinute == 0);
        Console.WriteLine(Math.Abs((offsetNow.UtcDateTime - utcNow).TotalSeconds) < 5);
        Console.WriteLine(new DateTimeOffset(now).Offset == offsetNow.Offset);

        int roundTrips = 0;
        int sameAsUnspecified = 0;
        int wholeMinutes = 0;
        int months = 0;
        for (int year = 1950; year <= 2060; year += 11)
        {
            for (int month = 1; month <= 12; month++)
            {
                DateTime utc = new DateTime(year, month, 15, 12, 0, 0, DateTimeKind.Utc);
                DateTime local = utc.ToLocalTime();
                months++;
                if (local.Kind == DateTimeKind.Local && local.ToUniversalTime() == utc)
                {
                    roundTrips++;
                }
                if (DateTime.SpecifyKind(utc, DateTimeKind.Unspecified).ToLocalTime() == local &&
                    DateTime.SpecifyKind(local, DateTimeKind.Unspecified).ToUniversalTime() == utc)
                {
                    sameAsUnspecified++;
                }
                if ((local - utc).Ticks % TimeSpan.TicksPerMinute == 0 && new DateTimeOffset(local).Offset == local - utc)
                {
                    wholeMinutes++;
                }
            }
        }
        Console.WriteLine(months + " " + roundTrips + " " + sameAsUnspecified + " " + wholeMinutes);

        DateTimeOffset fixedOffset = new DateTimeOffset(2024, 7, 1, 12, 0, 0, TimeSpan.FromHours(3));
        Console.WriteLine(fixedOffset.ToLocalTime().UtcDateTime == fixedOffset.UtcDateTime);
        Console.WriteLine(fixedOffset.LocalDateTime == fixedOffset.UtcDateTime.ToLocalTime());
        Console.WriteLine(DateTime.MaxValue.ToUniversalTime() <= DateTime.MaxValue && DateTime.MinValue.ToLocalTime() >= DateTime.MinValue);
        Console.WriteLine(new DateTime(2024, 1, 5, 0, 0, 0, DateTimeKind.Utc).ToString("%K") + new DateTime(2024, 1, 5).ToString("%K") + "|");
        string zone = new DateTime(2024, 1, 5, 12, 0, 0, DateTimeKind.Local).ToString("zzz");
        Console.WriteLine(zone.Length == 6 && (zone[0] == '+' || zone[0] == '-') && zone[3] == ':');

        // Across the transitions of any zone in a year, found day by day and then checked every 15 minutes: a local
        // time converted from UTC converts back to the same instant even in the hour the clock is set back, and keeps
        // its offset when shifted, formatted or turned into a DateTimeOffset.
        int failures = 0;
        DateTime day = new DateTime(2024, 1, 1, 0, 0, 0, DateTimeKind.Utc);
        for (int i = 0; i < 366; i++, day = day.AddDays(1))
        {
            if (day.ToLocalTime() - day == day.AddDays(1).ToLocalTime() - day.AddDays(1))
            {
                continue;
            }
            for (DateTime utc = day; utc < day.AddDays(1); utc = utc.AddMinutes(15))
            {
                DateTime local = utc.ToLocalTime();
                bool convertsBack = local.ToUniversalTime() == utc && local.AddTicks(1).ToUniversalTime() == utc.AddTicks(1) && local.Kind == DateTimeKind.Local;
                bool offsetsAgree = new DateTimeOffset(local).UtcDateTime == utc && local.ToString("o").EndsWith(local.ToString("zzz"));
                if (!convertsBack || !offsetsAgree || utc.IsDaylightSavingTime())
                {
                    failures++;
                }
            }
        }
        Console.WriteLine(failures);

        // Offsets in every era, local mean time included, are whole minutes within 14 hours of UTC, and conversions at
        // the ends of the range clamp instead of throwing.
        int eras = 0;
        for (int year = 1; year <= 2100; year += 7)
        {
            DateTime utc = new DateTime(year, 6, 1, 12, 0, 0, DateTimeKind.Utc);
            TimeSpan offset = new DateTimeOffset(utc).ToLocalTime().Offset;
            if (offset.Ticks % TimeSpan.TicksPerMinute == 0 && offset.Duration() <= TimeSpan.FromHours(14) && utc.ToLocalTime() - utc == offset)
            {
                eras++;
            }
        }
        Console.WriteLine(eras + " " + (DateTime.MinValue.ToUniversalTime() >= DateTime.MinValue) + " " + (DateTime.MaxValue.ToLocalTime() <= DateTime.MaxValue) + " " +
                          (DateTimeOffset.MinValue.ToLocalTime().UtcDateTime == DateTimeOffset.MinValue.UtcDateTime || DateTimeOffset.MinValue.ToLocalTime().DateTime == DateTime.MinValue) + " " +
                          (DateTimeOffset.MaxValue.ToLocalTime().UtcDateTime == DateTimeOffset.MaxValue.UtcDateTime || DateTimeOffset.MaxValue.ToLocalTime().DateTime == DateTime.MaxValue));
    }
}
