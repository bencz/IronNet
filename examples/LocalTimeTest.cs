using System;

// Local time conversions against .NET. The machine's time zone is unknown, so the program prints only what holds in
// every zone: offsets in whole minutes, conversions that round-trip away from transitions, the treatment of each
// DateTimeKind, and the consistency of Now, UtcNow and DateTimeOffset.Now. (Exact offsets were compared with .NET by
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
    }
}
