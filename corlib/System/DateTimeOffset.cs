// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/DateTimeOffset.cs
// (adapted for IronNet: the constructors and argument checks; the value is kept as UTC ticks and an offset in minutes).

namespace System
{
    /// <summary>
    /// Represents a point in time together with its offset from Coordinated Universal Time.
    /// </summary>
    public struct DateTimeOffset : IComparable, IFormattable, IComparable<DateTimeOffset>, IEquatable<DateTimeOffset>
    {
        public int CompareTo(DateTimeOffset value)
        {
            return Compare(this, value);
        }

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is DateTimeOffset))
            {
                throw new ArgumentException(SR.Arg_MustBeDateTimeOffset);
            }

            return CompareTo((DateTimeOffset)value);
        }

        private const long UnixEpochTicks = 621355968000000000;
        private const int MaxOffsetMinutes = 14 * 60;

        public static readonly DateTimeOffset MinValue = new DateTimeOffset(DateTime.MinTicks, TimeSpan.Zero);
        public static readonly DateTimeOffset MaxValue = new DateTimeOffset(DateTime.MaxTicks, TimeSpan.Zero);
        public static readonly DateTimeOffset UnixEpoch = new DateTimeOffset(UnixEpochTicks, TimeSpan.Zero);

        private readonly long _utcTicks;
        private readonly short _offsetMinutes;

        private DateTimeOffset(int validOffsetMinutes, long validUtcTicks)
        {
            _utcTicks = validUtcTicks;
            _offsetMinutes = (short)validOffsetMinutes;
        }

        // The checks of .NET's constructors, in their order: the offset, the clock time, then the UTC time.
        public DateTimeOffset(long ticks, TimeSpan offset) : this(ValidateOffset(offset), ValidateUtcTicks(new DateTime(ticks).Ticks, offset))
        {
        }

        // A Local or Unspecified time takes the local offset; a UTC time the zero offset.
        public DateTimeOffset(DateTime dateTime)
        {
            if (dateTime.Kind != DateTimeKind.Utc)
            {
                TimeSpan offset = DateTime.LocalUtcOffset(dateTime);
                _offsetMinutes = (short)ValidateOffset(offset);
                _utcTicks = ValidateUtcTicks(dateTime.Ticks, offset);
            }
            else
            {
                _offsetMinutes = 0;
                _utcTicks = dateTime.Ticks;
            }
        }

        public DateTimeOffset(DateTime dateTime, TimeSpan offset)
        {
            if (dateTime.Kind == DateTimeKind.Local)
            {
                if (offset != DateTime.LocalUtcOffset(dateTime))
                {
                    throw new ArgumentException(SR.Argument_OffsetLocalMismatch, nameof(offset));
                }
            }
            else if (dateTime.Kind == DateTimeKind.Utc)
            {
                if (offset.Ticks != 0)
                {
                    throw new ArgumentException(SR.Argument_OffsetUtcMismatch, nameof(offset));
                }
            }
            _offsetMinutes = (short)ValidateOffset(offset);
            _utcTicks = ValidateUtcTicks(dateTime.Ticks, offset);
        }

        public DateTimeOffset(int year, int month, int day, int hour, int minute, int second, TimeSpan offset)
        {
            _offsetMinutes = (short)ValidateOffset(offset);
            _utcTicks = ValidateUtcTicks(new DateTime(year, month, day, hour, minute, second).Ticks, offset);
        }

        public DateTimeOffset(int year, int month, int day, int hour, int minute, int second, int millisecond, TimeSpan offset)
        {
            _offsetMinutes = (short)ValidateOffset(offset);
            _utcTicks = ValidateUtcTicks(new DateTime(year, month, day, hour, minute, second, millisecond).Ticks, offset);
        }

        public static DateTimeOffset Now => new DateTimeOffset(DateTime.Now);
        public static DateTimeOffset UtcNow => new DateTimeOffset(DateTime.UtcNow);

        public DateTime Date => DateTime.Date;
        public DateTime DateTime => new DateTime(Ticks, DateTimeKind.Unspecified);
        public int Day => DateTime.Day;
        public DayOfWeek DayOfWeek => DateTime.DayOfWeek;
        public int DayOfYear => DateTime.DayOfYear;
        public int Hour => DateTime.Hour;
        public DateTime LocalDateTime => UtcDateTime.ToLocalTime();
        public int Millisecond => DateTime.Millisecond;
        public int Minute => DateTime.Minute;
        public int Month => DateTime.Month;
        public TimeSpan Offset => TimeSpan.FromMinutes(_offsetMinutes);
        public int Second => DateTime.Second;
        public long Ticks => _utcTicks + (long)_offsetMinutes * TimeSpan.TicksPerMinute;
        public TimeSpan TimeOfDay => DateTime.TimeOfDay;
        public DateTime UtcDateTime => new DateTime(_utcTicks, DateTimeKind.Utc);
        public long UtcTicks => _utcTicks;
        public int Year => DateTime.Year;

        public DateTimeOffset Add(TimeSpan timeSpan)
        {
            return new DateTimeOffset(DateTime.Add(timeSpan), Offset);
        }

        public DateTimeOffset AddDays(double days)
        {
            return new DateTimeOffset(DateTime.AddDays(days), Offset);
        }

        public DateTimeOffset AddHours(double hours)
        {
            return new DateTimeOffset(DateTime.AddHours(hours), Offset);
        }

        public DateTimeOffset AddMilliseconds(double milliseconds)
        {
            return new DateTimeOffset(DateTime.AddMilliseconds(milliseconds), Offset);
        }

        public DateTimeOffset AddMinutes(double minutes)
        {
            return new DateTimeOffset(DateTime.AddMinutes(minutes), Offset);
        }

        public DateTimeOffset AddMonths(int months)
        {
            return new DateTimeOffset(DateTime.AddMonths(months), Offset);
        }

        public DateTimeOffset AddSeconds(double seconds)
        {
            return new DateTimeOffset(DateTime.AddSeconds(seconds), Offset);
        }

        public DateTimeOffset AddTicks(long ticks)
        {
            return new DateTimeOffset(DateTime.AddTicks(ticks), Offset);
        }

        public DateTimeOffset AddYears(int years)
        {
            return new DateTimeOffset(DateTime.AddYears(years), Offset);
        }

        public DateTimeOffset Subtract(TimeSpan value)
        {
            return new DateTimeOffset(DateTime.Subtract(value), Offset);
        }

        public TimeSpan Subtract(DateTimeOffset value)
        {
            return new TimeSpan(_utcTicks - value._utcTicks);
        }

        public DateTimeOffset ToOffset(TimeSpan offset)
        {
            DateTime clock = new DateTime(_utcTicks) + offset;
            return new DateTimeOffset(ValidateOffset(offset), ValidateUtcTicks(clock.Ticks, offset));
        }

        // A local time beyond the DateTime range is clamped to it, as .NET does.
        public DateTimeOffset ToLocalTime()
        {
            TimeSpan offset = DateTime.LocalUtcOffset(UtcDateTime);
            long localTicks = _utcTicks + offset.Ticks;
            if ((ulong)localTicks > DateTime.MaxTicks)
            {
                localTicks = localTicks < DateTime.MinTicks ? DateTime.MinTicks : DateTime.MaxTicks;
            }
            return new DateTimeOffset(ValidateOffset(offset), ValidateUtcTicks(localTicks, offset));
        }

        public DateTimeOffset ToUniversalTime()
        {
            return new DateTimeOffset(_utcTicks, TimeSpan.Zero);
        }

        public long ToUnixTimeMilliseconds()
        {
            return (_utcTicks - UnixEpochTicks) / TimeSpan.TicksPerMillisecond;
        }

        public long ToUnixTimeSeconds()
        {
            return (_utcTicks - UnixEpochTicks) / TimeSpan.TicksPerSecond;
        }

        public static DateTimeOffset FromUnixTimeMilliseconds(long milliseconds)
        {
            const long minimum = -62135596800000;
            const long maximum = 253402300799999;
            if (milliseconds < minimum || milliseconds > maximum)
            {
                throw new ArgumentOutOfRangeException(nameof(milliseconds), milliseconds, SR.Format(SR.ArgumentOutOfRange_Range, minimum, maximum));
            }

            return new DateTimeOffset(UnixEpochTicks + milliseconds * TimeSpan.TicksPerMillisecond, TimeSpan.Zero);
        }

        public static DateTimeOffset FromUnixTimeSeconds(long seconds)
        {
            const long minimum = -62135596800;
            const long maximum = 253402300799;
            if (seconds < minimum || seconds > maximum)
            {
                throw new ArgumentOutOfRangeException(nameof(seconds), seconds, SR.Format(SR.ArgumentOutOfRange_Range, minimum, maximum));
            }

            return new DateTimeOffset(UnixEpochTicks + seconds * TimeSpan.TicksPerSecond, TimeSpan.Zero);
        }

        public static int Compare(DateTimeOffset left, DateTimeOffset right)
        {
            if (left._utcTicks < right._utcTicks)
            {
                return -1;
            }

            return left._utcTicks > right._utcTicks ? 1 : 0;
        }

        public static bool Equals(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks == right._utcTicks;
        }

        public bool EqualsExact(DateTimeOffset other)
        {
            return _utcTicks == other._utcTicks && _offsetMinutes == other._offsetMinutes;
        }

        public bool Equals(DateTimeOffset other)
        {
            return _utcTicks == other._utcTicks;
        }

        public override bool Equals(object value)
        {
            return value is DateTimeOffset && ((DateTimeOffset)value)._utcTicks == _utcTicks;
        }

        public override int GetHashCode()
        {
            return (int)_utcTicks ^ (int)(_utcTicks >> 32);
        }

        public override string ToString() => DateTimeFormat.Format(DateTime, null, null, Offset);

        public string ToString(string format) => DateTimeFormat.Format(DateTime, format, null, Offset);

        public string ToString(IFormatProvider formatProvider) => DateTimeFormat.Format(DateTime, null, formatProvider, Offset);

        public string ToString(string format, IFormatProvider formatProvider) => DateTimeFormat.Format(DateTime, format, formatProvider, Offset);

        public static implicit operator DateTimeOffset(DateTime dateTime) => new DateTimeOffset(dateTime);

        public static DateTimeOffset operator +(DateTimeOffset value, TimeSpan duration)
        {
            return value.Add(duration);
        }

        public static DateTimeOffset operator -(DateTimeOffset value, TimeSpan duration)
        {
            return value.Subtract(duration);
        }

        public static TimeSpan operator -(DateTimeOffset left, DateTimeOffset right)
        {
            return left.Subtract(right);
        }

        public static bool operator ==(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks == right._utcTicks;
        }

        public static bool operator !=(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks != right._utcTicks;
        }

        public static bool operator <(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks < right._utcTicks;
        }

        public static bool operator >(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks > right._utcTicks;
        }

        public static bool operator <=(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks <= right._utcTicks;
        }

        public static bool operator >=(DateTimeOffset left, DateTimeOffset right)
        {
            return left._utcTicks >= right._utcTicks;
        }

        private static int ValidateOffset(TimeSpan offset)
        {
            long minutes = offset.Ticks / TimeSpan.TicksPerMinute;
            if (offset.Ticks != minutes * TimeSpan.TicksPerMinute)
            {
                throw new ArgumentException(SR.Argument_OffsetPrecision, nameof(offset));
            }
            if (minutes < -MaxOffsetMinutes || minutes > MaxOffsetMinutes)
            {
                throw new ArgumentOutOfRangeException(nameof(offset), SR.Argument_OffsetOutOfRange);
            }
            return (int)minutes;
        }

        // The UTC ticks of the clock time clockTicks at a validated offset, which must lie in the DateTime range.
        private static long ValidateUtcTicks(long clockTicks, TimeSpan offset)
        {
            long utcTicks = clockTicks - offset.Ticks;
            if ((ulong)utcTicks > DateTime.MaxTicks)
            {
                throw new ArgumentOutOfRangeException(nameof(offset), SR.Argument_UTCOutOfRange);
            }
            return utcTicks;
        }
    }
}
