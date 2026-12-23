// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/DateTime.cs
// (adapted for IronNet: the arithmetic and argument checks; the value is kept as ticks and a kind field, and the local
// time conversions use the platform's zone rules).

using System.Runtime.CompilerServices;

namespace System
{
    /// <summary>
    /// Represents an instant expressed as a date and time in the Gregorian calendar.
    /// </summary>
    public struct DateTime : IComparable, IConvertible, IFormattable, IComparable<DateTime>, IEquatable<DateTime>
    {
        public const long MinTicks = 0;
        public const long MaxTicks = 3155378975999999999;

        private const long UnixEpochTicks = 621355968000000000;
        private const int DaysPerYear = 365;
        private const int DaysPer4Years = DaysPerYear * 4 + 1;
        private const int DaysPer100Years = DaysPer4Years * 25 - 1;
        private const int DaysPer400Years = DaysPer100Years * 4 + 1;

        private static readonly int[] DaysToMonth365 = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
        private static readonly int[] DaysToMonth366 = { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366 };

        public static readonly DateTime MinValue = new DateTime(MinTicks, DateTimeKind.Unspecified);
        public static readonly DateTime MaxValue = new DateTime(MaxTicks, DateTimeKind.Unspecified);

        // The kind of a local time converted from a UTC instant in daylight saving time that falls in the hour the clock
        // is set back: Kind reports it as Local, and the conversion back to UTC uses the daylight offset (.NET's
        // KindLocalAmbiguousDst).
        private const DateTimeKind LocalAmbiguousDst = (DateTimeKind)3;

        private readonly long _ticks;
        private readonly DateTimeKind _kind;

        public DateTime(long ticks) : this(ticks, DateTimeKind.Unspecified)
        {
        }

        public DateTime(long ticks, DateTimeKind kind)
        {
            ValidateTicks(ticks);
            ValidateKind(kind);
            _ticks = ticks;
            _kind = kind;
        }

        // Keeps an internal kind (LocalAmbiguousDst included) without validation, for results derived from this value.
        private DateTime(DateTimeKind internalKind, long ticks)
        {
            _ticks = ticks;
            _kind = internalKind;
        }

        public DateTime(int year, int month, int day) : this(year, month, day, 0, 0, 0, 0, DateTimeKind.Unspecified)
        {
        }

        public DateTime(int year, int month, int day, int hour, int minute, int second) : this(year, month, day, hour, minute, second, 0, DateTimeKind.Unspecified)
        {
        }

        public DateTime(int year, int month, int day, int hour, int minute, int second, DateTimeKind kind) : this(year, month, day, hour, minute, second, 0, kind)
        {
        }

        public DateTime(int year, int month, int day, int hour, int minute, int second, int millisecond) : this(year, month, day, hour, minute, second, millisecond, DateTimeKind.Unspecified)
        {
        }

        public DateTime(int year, int month, int day, int hour, int minute, int second, int millisecond, DateTimeKind kind)
        {
            ValidateKind(kind);
            _ticks = DateToTicks(year, month, day) + TimeToTicks(hour, minute, second) + ValidateMillisecond(millisecond) * TimeSpan.TicksPerMillisecond;
            _kind = kind;
        }

        public static DateTime Now => UtcNow.ToLocalTime();
        public static DateTime UtcNow => new DateTime(Environment.GetUtcNowTicks(), DateTimeKind.Utc);
        public static DateTime Today => Now.Date;

        public DateTime Date => new DateTime(_kind, _ticks - _ticks % TimeSpan.TicksPerDay);
        public int Day => GetDatePart(2);
        public DayOfWeek DayOfWeek => (DayOfWeek)((_ticks / TimeSpan.TicksPerDay + 1) % 7);
        public int DayOfYear => GetDatePart(3);
        public int Hour => (int)((_ticks / TimeSpan.TicksPerHour) % 24);
        public DateTimeKind Kind => _kind == LocalAmbiguousDst ? DateTimeKind.Local : _kind;
        public int Millisecond => (int)((_ticks / TimeSpan.TicksPerMillisecond) % 1000);
        public int Minute => (int)((_ticks / TimeSpan.TicksPerMinute) % 60);
        public int Month => GetDatePart(1);
        public int Second => (int)((_ticks / TimeSpan.TicksPerSecond) % 60);
        public long Ticks => _ticks;
        public TimeSpan TimeOfDay => new TimeSpan(_ticks % TimeSpan.TicksPerDay);
        public int Year => GetDatePart(0);

        public DateTime Add(TimeSpan value)
        {
            return AddTicks(value.Ticks);
        }

        // value units of ticksPerUnit ticks: the whole units, then the fraction truncated to a tick (DateTime.AddUnits).
        private DateTime AddUnits(double value, long maxUnitCount, long ticksPerUnit)
        {
            if (Math.Abs(value) > maxUnitCount)
            {
                ThrowAddOutOfRange();
            }

            double integralPart = Math.Truncate(value);
            double fractionalPart = value - integralPart;
            long ticks = (long)integralPart * ticksPerUnit;
            ticks += (long)(fractionalPart * ticksPerUnit);
            return AddTicks(ticks);
        }

        public DateTime AddDays(double value) => AddUnits(value, MaxDays, TimeSpan.TicksPerDay);

        public DateTime AddHours(double value) => AddUnits(value, MaxHours, TimeSpan.TicksPerHour);

        public DateTime AddMilliseconds(double value) => AddUnits(value, MaxMillis, TimeSpan.TicksPerMillisecond);

        public DateTime AddMinutes(double value) => AddUnits(value, MaxMinutes, TimeSpan.TicksPerMinute);

        public DateTime AddSeconds(double value) => AddUnits(value, MaxSeconds, TimeSpan.TicksPerSecond);

        public DateTime AddTicks(long value)
        {
            ulong ticks = (ulong)(_ticks + value);
            if (ticks > MaxTicks)
            {
                ThrowDateArithmetic(0);
            }
            return new DateTime(_kind, (long)ticks);
        }

        public DateTime AddMonths(int months)
        {
            if (months < -120000 || months > 120000)
            {
                throw new ArgumentOutOfRangeException(nameof(months), SR.ArgumentOutOfRange_DateTimeBadMonths);
            }

            int y = Year;
            int d = Day;
            int m = Month + months;
            int q = m > 0 ? (int)((uint)(m - 1) / 12) : m / 12 - 1;
            y += q;
            m -= q * 12;
            if (y < 1 || y > 9999)
            {
                ThrowDateArithmetic(2);
            }

            int[] daysTo = IsLeapYear(y) ? DaysToMonth366 : DaysToMonth365;
            int days = daysTo[m] - daysTo[m - 1];
            if (d > days)
            {
                d = days;
            }
            return new DateTime(_kind, DateToTicks(y, m, d) + _ticks % TimeSpan.TicksPerDay);
        }

        public DateTime AddYears(int value)
        {
            if (value < -10000 || value > 10000)
            {
                throw new ArgumentOutOfRangeException(nameof(value), SR.ArgumentOutOfRange_DateTimeBadYears);
            }

            int y = Year + value;
            if (y < 1 || y > 9999)
            {
                ThrowDateArithmetic(0);
            }

            int m = Month;
            int d = Day;
            if (m == 2 && d == 29 && !IsLeapYear(y))
            {
                d = 28;
            }
            return new DateTime(_kind, DateToTicks(y, m, d) + _ticks % TimeSpan.TicksPerDay);
        }

        // The largest number of each unit that AddUnits accepts: the span from MinValue to the end of year 9999.
        private const long DaysTo10000 = 3652059;
        private const long MaxDays = DaysTo10000;
        private const long MaxHours = DaysTo10000 * 24;
        private const long MaxMinutes = DaysTo10000 * 24 * 60;
        private const long MaxSeconds = DaysTo10000 * 24 * 3600;
        private const long MaxMillis = DaysTo10000 * 24 * 3600 * 1000;

        private static void ThrowTicksOutOfRange() => throw new ArgumentOutOfRangeException("ticks", SR.ArgumentOutOfRange_DateTimeBadTicks);

        private static void ThrowInvalidKind() => throw new ArgumentException(SR.Argument_InvalidDateTimeKind, "kind");

        private static void ThrowMillisecondOutOfRange() => throw new ArgumentOutOfRangeException("millisecond", SR.Format(SR.ArgumentOutOfRange_Range, 0, 999));

        // The parameter .NET names: 0 for value, 1 for the TimeSpan operand of an operator, 2 for months.
        private static void ThrowDateArithmetic(int param) => throw new ArgumentOutOfRangeException(param == 0 ? "value" : param == 1 ? "t" : "months", SR.ArgumentOutOfRange_DateArithmetic);

        private static void ThrowAddOutOfRange() => throw new ArgumentOutOfRangeException("value", SR.ArgumentOutOfRange_AddValue);

        public TimeSpan Subtract(DateTime value)
        {
            return new TimeSpan(_ticks - value._ticks);
        }

        public DateTime Subtract(TimeSpan value)
        {
            ulong ticks = (ulong)(_ticks - value.Ticks);
            if (ticks > MaxTicks)
            {
                ThrowDateArithmetic(0);
            }
            return new DateTime(_kind, (long)ticks);
        }

        public DateTime ToLocalTime()
        {
            if (Kind == DateTimeKind.Local)
            {
                return this;
            }

            long offset = UtcOffsetAtUtc(_ticks, out bool isDaylightSaving);
            long localTicks = _ticks + offset;
            if (localTicks < MinTicks || localTicks > MaxTicks)
            {
                return new DateTime(localTicks < MinTicks ? MinTicks : MaxTicks, DateTimeKind.Local);
            }
            bool isAmbiguousDst = isDaylightSaving && UtcOffsetAtLocal(localTicks, false, out _) != offset;
            return new DateTime(isAmbiguousDst ? LocalAmbiguousDst : DateTimeKind.Local, localTicks);
        }

        public bool IsDaylightSavingTime()
        {
            if (_kind == DateTimeKind.Utc)
            {
                return false;
            }

            UtcOffsetAtLocal(_ticks, _kind == LocalAmbiguousDst, out bool isDaylightSaving);
            return isDaylightSaving;
        }

        public DateTime ToUniversalTime()
        {
            if (_kind == DateTimeKind.Utc)
            {
                return this;
            }

            long utcTicks = AddTicksClamped(_ticks, -UtcOffsetAtLocal(_ticks, _kind == LocalAmbiguousDst, out _));
            return new DateTime(utcTicks, DateTimeKind.Utc);
        }

        // The offset of the local time zone from UTC at value: value is a UTC instant when its Kind is Utc, a local time
        // otherwise (the rule of TimeZoneInfo.Local.GetUtcOffset).
        internal static TimeSpan LocalUtcOffset(DateTime value)
        {
            return new TimeSpan(value._kind == DateTimeKind.Utc ? UtcOffsetAtUtc(value._ticks, out _) : UtcOffsetAtLocal(value._ticks, value._kind == LocalAmbiguousDst, out _));
        }

        // The local offset in ticks at the UTC instant utcTicks, from the platform's time-zone rules; zero (UTC) when
        // the platform cannot convert the instant, as .NET uses UTC when it finds no local time zone.
        private static long UtcOffsetAtUtc(long utcTicks, out bool isDaylightSaving)
        {
            long unixSeconds = (utcTicks - UnixEpochTicks) / TimeSpan.TicksPerSecond;
            if (utcTicks < UnixEpochTicks && (utcTicks - UnixEpochTicks) % TimeSpan.TicksPerSecond != 0)
            {
                unixSeconds--;
            }

            long packed = GetLocalUtcOffsetCore(unixSeconds);
            if (packed == long.MinValue)
            {
                isDaylightSaving = false;
                return 0;
            }
            isDaylightSaving = (packed & 1) != 0;
            return NormalizeUtcOffsetSeconds(packed >> 1, BaseUtcOffsetSeconds()) * TimeSpan.TicksPerSecond;
        }

        // The offset TimeZoneInfo derives from a zone's offset: zone data may carry seconds (local mean time), and
        // TimeZoneInfo keeps the difference from the base offset as the hours and minutes of a TimeSpan, which drops whole
        // days and seconds (TZif_CalculateTransitionOffsetFromBase); the result is then held within 14 hours of UTC
        // (NormalizeAdjustmentRuleOffset).
        private static long NormalizeUtcOffsetSeconds(long offsetSeconds, long baseSeconds)
        {
            long delta = offsetSeconds - baseSeconds;
            if (delta % 60 != 0)
            {
                delta = delta / 3600 % 24 * 3600 + delta / 60 % 60 * 60;
            }
            long offset = baseSeconds + delta;
            const long maxOffsetSeconds = 14 * 3600;
            return offset > maxOffsetSeconds ? maxOffsetSeconds : offset < -maxOffsetSeconds ? -maxOffsetSeconds : offset;
        }

        // The standard offset of the local zone now (TimeZoneInfo.Local.BaseUtcOffset), in whole minutes: the offset
        // without daylight saving time among those in force now and half a year before and after.
        private static long BaseUtcOffsetSeconds()
        {
            int cachedMinutes = s_baseUtcOffsetMinutes;
            if (cachedMinutes != int.MinValue)
            {
                return cachedMinutes * 60L;
            }

            long nowSeconds = (Environment.GetUtcNowTicks() - UnixEpochTicks) / TimeSpan.TicksPerSecond;
            int minutes = 0;
            long[] probes = { nowSeconds, nowSeconds - 183 * 86400L, nowSeconds + 183 * 86400L };
            for (int i = 0; i < probes.Length; i++)
            {
                long packed = GetLocalUtcOffsetCore(probes[i]);
                if (packed != long.MinValue && (packed & 1) == 0)
                {
                    minutes = (int)((packed >> 1) / 60);
                    break;
                }
            }
            // An int is written atomically, so a thread reads either the sentinel or the computed value.
            s_baseUtcOffsetMinutes = minutes;
            return minutes * 60L;
        }

        private static int s_baseUtcOffsetMinutes = int.MinValue;

        // The local offset in ticks that applies to the local time localTicks, and whether it is a daylight saving
        // offset. A local time that occurs twice (when the clock is set back) takes the standard offset, the one without
        // daylight saving time, unless preferDaylight (the kind LocalAmbiguousDst) asks for the daylight one; a local
        // time that never occurs (when the clock is set forward) takes the standard offset. This is the rule of
        // TimeZoneInfo.GetUtcOffset and TimeZoneInfo.IsDaylightSavingTime. The candidates are the offsets in force a
        // day before and a day after; one is valid when converting back with it lands on a UTC instant that has it.
        private static long UtcOffsetAtLocal(long localTicks, bool preferDaylight, out bool isDaylightSaving)
        {
            long before = UtcOffsetAtUtc(ClampTicks(localTicks - TimeSpan.TicksPerDay), out bool beforeDst);
            long after = UtcOffsetAtUtc(ClampTicks(localTicks + TimeSpan.TicksPerDay), out bool afterDst);
            bool beforeValid = UtcOffsetAtUtc(ClampTicks(localTicks - before), out _) == before;
            bool afterValid = UtcOffsetAtUtc(ClampTicks(localTicks - after), out _) == after;

            bool takeAfter;
            if (before == after || (beforeValid && !afterValid))
            {
                takeAfter = false;
            }
            else if (afterValid && !beforeValid)
            {
                takeAfter = true;
            }
            else if (beforeValid && preferDaylight && beforeDst != afterDst)
            {
                takeAfter = afterDst;
            }
            else
            {
                takeAfter = beforeDst && !afterDst;
            }
            isDaylightSaving = takeAfter ? afterDst : beforeDst;
            return takeAfter ? after : before;
        }

        private static long ClampTicks(long ticks)
        {
            return ticks < MinTicks ? MinTicks : ticks > MaxTicks ? MaxTicks : ticks;
        }

        [MethodImpl(MethodImplOptions.InternalCall)]
        private static extern long GetLocalUtcOffsetCore(long unixSecondsUtc);

        public static DateTime SpecifyKind(DateTime value, DateTimeKind kind)
        {
            ValidateKind(kind);
            return new DateTime(kind, value._ticks);
        }

        public static int Compare(DateTime left, DateTime right)
        {
            if (left._ticks < right._ticks)
            {
                return -1;
            }

            return left._ticks > right._ticks ? 1 : 0;
        }

        public static bool Equals(DateTime left, DateTime right)
        {
            return left._ticks == right._ticks;
        }

        public static int DaysInMonth(int year, int month)
        {
            if (month < 1 || month > 12)
            {
                throw new ArgumentOutOfRangeException(nameof(month), month, SR.ArgumentOutOfRange_Month);
            }

            // IsLeapYear checks the year.
            int[] days = IsLeapYear(year) ? DaysToMonth366 : DaysToMonth365;
            return days[month] - days[month - 1];
        }
        public static bool IsLeapYear(int year)
        {
            if (year < 1 || year > 9999)
            {
                throw new ArgumentOutOfRangeException(nameof(year), SR.ArgumentOutOfRange_Year);
            }

            return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        }

        public override bool Equals(object value)
        {
            return value is DateTime && ((DateTime)value)._ticks == _ticks;
        }

        public override int GetHashCode()
        {
            return (int)_ticks ^ (int)(_ticks >> 32);
        }

        public override string ToString() => DateTimeFormat.Format(this, null, null);

        public string ToString(string format) => DateTimeFormat.Format(this, format, null);

        public string ToString(IFormatProvider provider) => DateTimeFormat.Format(this, null, provider);

        public string ToString(string format, IFormatProvider provider) => DateTimeFormat.Format(this, format, provider);

        public string ToLongDateString() => DateTimeFormat.Format(this, "D", null);

        public string ToLongTimeString() => DateTimeFormat.Format(this, "T", null);

        public string ToShortDateString() => DateTimeFormat.Format(this, "d", null);

        public string ToShortTimeString() => DateTimeFormat.Format(this, "t", null);

        public static DateTime operator +(DateTime d, TimeSpan t)
        {
            ulong ticks = (ulong)(d._ticks + t.Ticks);
            if (ticks > MaxTicks)
            {
                ThrowDateArithmetic(1);
            }
            return new DateTime(d._kind, (long)ticks);
        }

        public static DateTime operator -(DateTime d, TimeSpan t)
        {
            ulong ticks = (ulong)(d._ticks - t.Ticks);
            if (ticks > MaxTicks)
            {
                ThrowDateArithmetic(1);
            }
            return new DateTime(d._kind, (long)ticks);
        }

        public static TimeSpan operator -(DateTime left, DateTime right)
        {
            return left.Subtract(right);
        }

        public static bool operator ==(DateTime left, DateTime right)
        {
            return left._ticks == right._ticks;
        }

        public static bool operator !=(DateTime left, DateTime right)
        {
            return left._ticks != right._ticks;
        }

        public static bool operator <(DateTime left, DateTime right)
        {
            return left._ticks < right._ticks;
        }

        public static bool operator >(DateTime left, DateTime right)
        {
            return left._ticks > right._ticks;
        }

        public static bool operator <=(DateTime left, DateTime right)
        {
            return left._ticks <= right._ticks;
        }

        public static bool operator >=(DateTime left, DateTime right)
        {
            return left._ticks >= right._ticks;
        }

        private static long DateToTicks(int year, int month, int day)
        {
            if (year < 1 || year > 9999 || month < 1 || month > 12 || day < 1)
            {
                throw new ArgumentOutOfRangeException(null, SR.ArgumentOutOfRange_BadYearMonthDay);
            }

            int[] days = IsLeapYear(year) ? DaysToMonth366 : DaysToMonth365;
            if (day > days[month] - days[month - 1])
            {
                throw new ArgumentOutOfRangeException(null, SR.ArgumentOutOfRange_BadYearMonthDay);
            }

            int previousYear = year - 1;
            int totalDays = previousYear * 365 + previousYear / 4 - previousYear / 100 + previousYear / 400 + days[month - 1] + day - 1;
            return (long)totalDays * TimeSpan.TicksPerDay;
        }
        private static long TimeToTicks(int hour, int minute, int second)
        {
            if ((uint)hour >= 24 || (uint)minute >= 60 || (uint)second >= 60)
            {
                throw new ArgumentOutOfRangeException(null, SR.ArgumentOutOfRange_BadHourMinuteSecond);
            }

            return ((long)hour * 3600 + minute * 60 + second) * TimeSpan.TicksPerSecond;
        }
        private int GetDatePart(int part)
        {
            int days = (int)(_ticks / TimeSpan.TicksPerDay);
            int years400 = days / DaysPer400Years;
            days -= years400 * DaysPer400Years;
            int years100 = days / DaysPer100Years;
            if (years100 == 4)
            {
                years100 = 3;
            }

            days -= years100 * DaysPer100Years;
            int years4 = days / DaysPer4Years;
            days -= years4 * DaysPer4Years;
            int years1 = days / DaysPerYear;
            if (years1 == 4)
            {
                years1 = 3;
            }

            if (part == 0)
            {
                return years400 * 400 + years100 * 100 + years4 * 4 + years1 + 1;
            }

            days -= years1 * DaysPerYear;
            if (part == 3)
            {
                return days + 1;
            }

            int year = years400 * 400 + years100 * 100 + years4 * 4 + years1 + 1;
            int[] daysToMonth = IsLeapYear(year) ? DaysToMonth366 : DaysToMonth365;
            int month = (days >> 5) + 1;
            while (days >= daysToMonth[month])
            {
                month++;
            }

            if (part == 1)
            {
                return month;
            }

            return days - daysToMonth[month - 1] + 1;
        }

        private static int ValidateMillisecond(int millisecond)
        {
            if ((uint)millisecond >= 1000)
            {
                ThrowMillisecondOutOfRange();
            }

            return millisecond;
        }

        private static void ValidateTicks(long ticks)
        {
            if ((ulong)ticks > MaxTicks)
            {
                ThrowTicksOutOfRange();
            }
        }
        private static void ValidateKind(DateTimeKind kind)
        {
            if ((uint)kind > (uint)DateTimeKind.Local)
            {
                ThrowInvalidKind();
            }
        }
        private static long AddTicksClamped(long ticks, long value)
        {
            if (value > MaxTicks - ticks)
            {
                return MaxTicks;
            }

            if (value < -ticks)
            {
                return MinTicks;
            }

            return ticks + value;
        }

        public int CompareTo(DateTime value)
        {
            return Compare(this, value);
        }

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is DateTime))
            {
                throw new ArgumentException(SR.Arg_MustBeDateTime);
            }

            return CompareTo((DateTime)value);
        }

        public bool Equals(DateTime value)
        {
            return _ticks == value._ticks;
        }

        //
        // IConvertible implementation
        //

        public TypeCode GetTypeCode() => TypeCode.DateTime;

        private static InvalidCastException InvalidCast(string to) => new InvalidCastException(SR.Format(SR.InvalidCast_FromTo, nameof(DateTime), to));

        bool IConvertible.ToBoolean(IFormatProvider provider) => throw InvalidCast(nameof(Boolean));

        char IConvertible.ToChar(IFormatProvider provider) => throw InvalidCast(nameof(Char));

        sbyte IConvertible.ToSByte(IFormatProvider provider) => throw InvalidCast(nameof(SByte));

        byte IConvertible.ToByte(IFormatProvider provider) => throw InvalidCast(nameof(Byte));

        short IConvertible.ToInt16(IFormatProvider provider) => throw InvalidCast(nameof(Int16));

        ushort IConvertible.ToUInt16(IFormatProvider provider) => throw InvalidCast(nameof(UInt16));

        int IConvertible.ToInt32(IFormatProvider provider) => throw InvalidCast(nameof(Int32));

        uint IConvertible.ToUInt32(IFormatProvider provider) => throw InvalidCast(nameof(UInt32));

        long IConvertible.ToInt64(IFormatProvider provider) => throw InvalidCast(nameof(Int64));

        ulong IConvertible.ToUInt64(IFormatProvider provider) => throw InvalidCast(nameof(UInt64));

        float IConvertible.ToSingle(IFormatProvider provider) => throw InvalidCast(nameof(Single));

        double IConvertible.ToDouble(IFormatProvider provider) => throw InvalidCast(nameof(Double));

        decimal IConvertible.ToDecimal(IFormatProvider provider) => throw InvalidCast(nameof(Decimal));

        DateTime IConvertible.ToDateTime(IFormatProvider provider) => this;

        object IConvertible.ToType(Type type, IFormatProvider provider) => Convert.DefaultToType(this, type, provider);
    }
}
