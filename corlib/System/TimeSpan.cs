// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/TimeSpan.cs
// (adapted for IronNet: the constructors, arithmetic and argument checks; formatting is in TimeSpanFormat.cs).

using System.Globalization;

namespace System
{
    /// <summary>
    /// Represents a time interval with a resolution of one hundred nanoseconds.
    /// </summary>
    public struct TimeSpan : IComparable, IFormattable, IComparable<TimeSpan>, IEquatable<TimeSpan>
    {
        public int CompareTo(TimeSpan value)
        {
            return Compare(this, value);
        }

        public int CompareTo(object value)
        {
            if (value == null)
            {
                return 1;
            }
            if (!(value is TimeSpan))
            {
                throw new ArgumentException(SR.Arg_MustBeTimeSpan);
            }

            return CompareTo((TimeSpan)value);
        }

        public bool Equals(TimeSpan value)
        {
            return _ticks == value._ticks;
        }

        public const long TicksPerMillisecond = 10000;
        public const long TicksPerSecond = TicksPerMillisecond * 1000;
        public const long TicksPerMinute = TicksPerSecond * 60;
        public const long TicksPerHour = TicksPerMinute * 60;
        public const long TicksPerDay = TicksPerHour * 24;

        public static readonly TimeSpan Zero = new TimeSpan(0);
        public static readonly TimeSpan MaxValue = new TimeSpan(Int64.MaxValue);
        public static readonly TimeSpan MinValue = new TimeSpan(Int64.MinValue);

        private readonly long _ticks;

        public TimeSpan(long ticks)
        {
            _ticks = ticks;
        }

        public TimeSpan(int hours, int minutes, int seconds)
        {
            // Bounded by 2^44, so the sum cannot overflow.
            long totalSeconds = (long)hours * 3600 + (long)minutes * 60 + seconds;
            if (totalSeconds > Int64.MaxValue / TicksPerSecond || totalSeconds < Int64.MinValue / TicksPerSecond)
            {
                throw new ArgumentOutOfRangeException(null, SR.Overflow_TimeSpanTooLong);
            }
            _ticks = totalSeconds * TicksPerSecond;
        }

        public TimeSpan(int days, int hours, int minutes, int seconds) : this(days, hours, minutes, seconds, 0)
        {
        }

        // The sum is computed in microseconds and may wrap for extreme arguments, as in .NET, which tests the wrapped value.
        public TimeSpan(int days, int hours, int minutes, int seconds, int milliseconds)
        {
            long totalMicroseconds = unchecked(days * 86400000000L + hours * 3600000000L + minutes * 60000000L + seconds * 1000000L + milliseconds * 1000L);
            if (totalMicroseconds > Int64.MaxValue / 10 || totalMicroseconds < Int64.MinValue / 10)
            {
                throw new ArgumentOutOfRangeException(null, SR.Overflow_TimeSpanTooLong);
            }

            _ticks = totalMicroseconds * 10;
        }

        public long Ticks => _ticks;
        public int Days => (int)(_ticks / TicksPerDay);
        public int Hours => (int)((_ticks / TicksPerHour) % 24);
        public int Minutes => (int)((_ticks / TicksPerMinute) % 60);
        public int Seconds => (int)((_ticks / TicksPerSecond) % 60);
        public int Milliseconds => (int)((_ticks / TicksPerMillisecond) % 1000);

        public double TotalDays => (double)_ticks / TicksPerDay;
        public double TotalHours => (double)_ticks / TicksPerHour;
        public double TotalMinutes => (double)_ticks / TicksPerMinute;
        public double TotalSeconds => (double)_ticks / TicksPerSecond;
        public double TotalMilliseconds => (double)_ticks / TicksPerMillisecond;

        public static TimeSpan FromDays(double value)
        {
            return Interval(value, 86400000);
        }

        public static TimeSpan FromHours(double value)
        {
            return Interval(value, 3600000);
        }

        public static TimeSpan FromMinutes(double value)
        {
            return Interval(value, 60000);
        }

        public static TimeSpan FromSeconds(double value)
        {
            return Interval(value, 1000);
        }

        public static TimeSpan FromMilliseconds(double value)
        {
            return Interval(value, 1);
        }

        public static TimeSpan FromTicks(long value)
        {
            return new TimeSpan(value);
        }

        public TimeSpan Add(TimeSpan value)
        {
            long ticks = _ticks + value._ticks;
            if (((_ticks ^ value._ticks) >= 0) && ((_ticks ^ ticks) < 0))
            {
                throw new OverflowException(SR.Overflow_TimeSpanTooLong);
            }

            return new TimeSpan(ticks);
        }

        public TimeSpan Subtract(TimeSpan value)
        {
            long ticks = _ticks - value._ticks;
            if (((_ticks ^ value._ticks) < 0) && ((_ticks ^ ticks) < 0))
            {
                throw new OverflowException(SR.Overflow_TimeSpanTooLong);
            }

            return new TimeSpan(ticks);
        }

        public TimeSpan Negate()
        {
            if (_ticks == Int64.MinValue)
            {
                throw new OverflowException(SR.Overflow_NegateTwosCompNum);
            }

            return new TimeSpan(-_ticks);
        }

        public TimeSpan Duration()
        {
            if (_ticks == Int64.MinValue)
            {
                throw new OverflowException(SR.Overflow_Duration);
            }

            return new TimeSpan(_ticks < 0 ? -_ticks : _ticks);
        }

        public static int Compare(TimeSpan left, TimeSpan right)
        {
            if (left._ticks < right._ticks)
            {
                return -1;
            }

            return left._ticks > right._ticks ? 1 : 0;
        }

        public static bool Equals(TimeSpan left, TimeSpan right)
        {
            return left._ticks == right._ticks;
        }

        public override bool Equals(object value)
        {
            return value is TimeSpan && ((TimeSpan)value)._ticks == _ticks;
        }

        public override int GetHashCode()
        {
            return (int)_ticks ^ (int)(_ticks >> 32);
        }

        public override string ToString() => TimeSpanFormat.FormatC(this);

        public string ToString(string format) => TimeSpanFormat.Format(this, format, null);

        public string ToString(string format, IFormatProvider formatProvider) => TimeSpanFormat.Format(this, format, formatProvider);

        public static TimeSpan operator +(TimeSpan value) => value;

        public static TimeSpan operator +(TimeSpan left, TimeSpan right)
        {
            return left.Add(right);
        }

        public static TimeSpan operator -(TimeSpan left, TimeSpan right)
        {
            return left.Subtract(right);
        }

        public static TimeSpan operator -(TimeSpan value)
        {
            return value.Negate();
        }

        public static bool operator ==(TimeSpan left, TimeSpan right)
        {
            return left._ticks == right._ticks;
        }

        public static bool operator !=(TimeSpan left, TimeSpan right)
        {
            return left._ticks != right._ticks;
        }

        public static bool operator <(TimeSpan left, TimeSpan right)
        {
            return left._ticks < right._ticks;
        }

        public static bool operator >(TimeSpan left, TimeSpan right)
        {
            return left._ticks > right._ticks;
        }

        public static bool operator <=(TimeSpan left, TimeSpan right)
        {
            return left._ticks <= right._ticks;
        }

        public static bool operator >=(TimeSpan left, TimeSpan right)
        {
            return left._ticks >= right._ticks;
        }

        private static TimeSpan Interval(double value, double millisecondsPerUnit)
        {
            if (Double.IsNaN(value))
            {
                throw new ArgumentException(SR.Arg_CannotBeNaN);
            }

            double ticks = value * (millisecondsPerUnit * TicksPerMillisecond);
            if (ticks > Int64.MaxValue || ticks < Int64.MinValue)
            {
                throw new OverflowException(SR.Overflow_TimeSpanTooLong);
            }

            // 2^63 itself passes the range test, because Int64.MaxValue converts to 2^63; .NET saturates it to Int64.MaxValue.
            return new TimeSpan(ticks >= Int64.MaxValue ? Int64.MaxValue : (long)ticks);
        }
    }
}
