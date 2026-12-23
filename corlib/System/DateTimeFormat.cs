// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Globalization/DateTimeFormat.cs
// (adapted for IronNet: formats into a StringBuilder instead of a span builder of UTF-16 or UTF-8 units; the
// standard formats "o", "r", "s", "u" and the invariant default write the same characters as the fast paths of .NET;
// only the Gregorian calendar of the invariant DateTimeFormatInfo exists, so the Hebrew and Japanese branches and the
// genitive month names are gone; the local offset comes from DateTime.LocalUtcOffset).

using System.Globalization;
using System.Text;

namespace System
{
    /*
     Customized format patterns:
     Patterns   Description                           Example
     =========  ===================================== ========
        "h"     hour (12-hour clock)w/o leading zero  3
        "hh"    hour (12-hour clock)with leading zero 03
        "H"     hour (24-hour clock)w/o leading zero  8
        "HH"    hour (24-hour clock)with leading zero 08
        "m"     minute w/o leading zero
        "mm"    minute with leading zero
        "s"     second w/o leading zero
        "ss"    second with leading zero
        "f"..   second fraction (1 to 7 digits)
        "F"..   second fraction (up to 1 to 7 digits, trailing zeros removed)
        "t"     first character of AM/PM designator   A
        "tt"    AM/PM designator                      AM
        "d"     day w/o leading zero                  1
        "dd"    day with leading zero                 01
        "ddd"   short weekday name (abbreviation)     Mon
        "dddd"  full weekday name                     Monday
        "M"     month w/o leading zero                2
        "MM"    month with leading zero               02
        "MMM"   short month name (abbreviation)       Feb
        "MMMM"  full month name                       February
        "y"     two digit year (year % 100) w/o leading zero
        "yy"    two digit year (year % 100) with leading zero
        "yyy".. year with leading zeroes              2000
        "z"     timezone offset w/o leading zero      -8
        "zz"    timezone offset with leading zero     -08
        "zzz"   full timezone offset                  -07:30
        "K"     Local: "zzz", Utc: "Z", Unspecified: "", DateTimeOffset: "zzz"
        "g"     the current era name                  A.D.
        ":"     time separator
        "/"     date separator
        "'" '"' quoted string
        "%"     used to quote a single pattern character
        "\"     escaped character
        other characters are inserted as they are.
    */
    internal static class DateTimeFormat
    {
        internal const int MaxSecondsFractionDigits = 7;
        internal const long NullOffset = long.MinValue;

        internal const string RoundtripFormat = "yyyy'-'MM'-'dd'T'HH':'mm':'ss.fffffffK";

        // 10^0 .. 10^7, the divisors that keep the leading digits of a seven-digit tick fraction.
        private static readonly int[] s_powersOf10 = { 1, 10, 100, 1000, 10000, 100000, 1000000, 10000000 };

        internal static void FormatDigits(StringBuilder outputBuffer, int value, int minimumLength)
        {
            outputBuffer.Append(Number.UInt32ToDecStr((uint)value, minimumLength));
        }

        internal static int Pow10UpToMaxFractionDigits(int pow) => s_powersOf10[pow];

        internal static int ParseRepeatPattern(string format, int pos, char patternChar)
        {
            int index = pos + 1;
            while ((uint)index < (uint)format.Length && format[index] == patternChar)
            {
                index++;
            }
            return index - pos;
        }

        private static string FormatDayOfWeek(int dayOfWeek, int repeat, DateTimeFormatInfo dtfi)
        {
            if (repeat == 3)
            {
                return dtfi.GetAbbreviatedDayName((DayOfWeek)dayOfWeek);
            }
            return dtfi.GetDayName((DayOfWeek)dayOfWeek);
        }

        private static string FormatMonth(int month, int repeatCount, DateTimeFormatInfo dtfi)
        {
            if (repeatCount == 3)
            {
                return dtfi.GetAbbreviatedMonthName(month);
            }
            return dtfi.GetMonthName(month);
        }

        // The pos should point to a quote character. This method appends to result the string enclosed by the quote
        // character and returns the number of characters read, quotes included.
        internal static int ParseQuoteString(string format, int pos, StringBuilder result)
        {
            int formatLen = format.Length;
            int beginPos = pos;
            char quoteChar = format[pos++];

            bool foundQuote = false;
            while (pos < formatLen)
            {
                char ch = format[pos++];
                if (ch == quoteChar)
                {
                    foundQuote = true;
                    break;
                }
                else if (ch == '\\')
                {
                    // An escaped character is also supported in the quoted string.
                    if (pos < formatLen)
                    {
                        result.Append(format[pos++]);
                    }
                    else
                    {
                        throw new FormatException(SR.Format_InvalidString);
                    }
                }
                else
                {
                    result.Append(ch);
                }
            }

            if (!foundQuote)
            {
                throw new FormatException(SR.Format(SR.Format_BadQuote, quoteChar));
            }

            return pos - beginPos;
        }

        // The character after pos, or -1 at the end of the format.
        internal static int ParseNextChar(string format, int pos)
        {
            if ((uint)(pos + 1) >= (uint)format.Length)
            {
                return -1;
            }
            return format[pos + 1];
        }

        private static void FormatCustomized(DateTime dateTime, string format, DateTimeFormatInfo dtfi, TimeSpan offset, StringBuilder result)
        {
            // Set while only hour, minute and second fields were formatted (the 'z' rule for time-only values).
            bool bTimeOnly = true;

            int i = 0;
            int tokenLen, hour12;

            while (i < format.Length)
            {
                char ch = format[i];
                int nextChar;
                switch (ch)
                {
                    case 'g':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        result.Append(dtfi.GetEraName(1));
                        break;

                    case 'h':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        hour12 = dateTime.Hour;
                        if (hour12 > 12)
                        {
                            hour12 -= 12;
                        }
                        else if (hour12 == 0)
                        {
                            hour12 = 12;
                        }
                        FormatDigits(result, hour12, Math.Min(tokenLen, 2));
                        break;

                    case 'H':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        FormatDigits(result, dateTime.Hour, Math.Min(tokenLen, 2));
                        break;

                    case 'm':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        FormatDigits(result, dateTime.Minute, Math.Min(tokenLen, 2));
                        break;

                    case 's':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        FormatDigits(result, dateTime.Second, Math.Min(tokenLen, 2));
                        break;

                    case 'f':
                    case 'F':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        if (tokenLen <= MaxSecondsFractionDigits)
                        {
                            int fraction = (int)(dateTime.Ticks % TimeSpan.TicksPerSecond);
                            fraction /= Pow10UpToMaxFractionDigits(MaxSecondsFractionDigits - tokenLen);
                            if (ch == 'f')
                            {
                                FormatDigits(result, fraction, tokenLen);
                            }
                            else
                            {
                                int effectiveDigits = tokenLen;
                                while (effectiveDigits > 0)
                                {
                                    if (fraction % 10 == 0)
                                    {
                                        fraction /= 10;
                                        effectiveDigits--;
                                    }
                                    else
                                    {
                                        break;
                                    }
                                }
                                if (effectiveDigits > 0)
                                {
                                    FormatDigits(result, fraction, effectiveDigits);
                                }
                                else
                                {
                                    // No fraction to emit, so see if we should remove decimal also.
                                    if (result.Length > 0 && result[result.Length - 1] == '.')
                                    {
                                        result.Length--;
                                    }
                                }
                            }
                        }
                        else
                        {
                            throw new FormatException(SR.Format_InvalidString);
                        }
                        break;

                    case 't':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        if (tokenLen == 1)
                        {
                            string designator = dateTime.Hour < 12 ? dtfi.AMDesignator : dtfi.PMDesignator;
                            if (designator.Length >= 1)
                            {
                                result.Append(designator[0]);
                            }
                        }
                        else
                        {
                            result.Append(dateTime.Hour < 12 ? dtfi.AMDesignator : dtfi.PMDesignator);
                        }
                        break;

                    case 'd':
                        // 1: day of month without leading zero; 2: with leading zero; 3: abbreviated day of week;
                        // 4 or more: full day of week.
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        if (tokenLen <= 2)
                        {
                            FormatDigits(result, dateTime.Day, tokenLen);
                        }
                        else
                        {
                            result.Append(FormatDayOfWeek((int)dateTime.DayOfWeek, tokenLen, dtfi));
                        }
                        bTimeOnly = false;
                        break;

                    case 'M':
                        // 1: month without leading zero; 2: with leading zero; 3: abbreviated name; 4 or more: full name.
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        int month = dateTime.Month;
                        if (tokenLen <= 2)
                        {
                            FormatDigits(result, month, tokenLen);
                        }
                        else
                        {
                            result.Append(FormatMonth(month, tokenLen, dtfi));
                        }
                        bTimeOnly = false;
                        break;

                    case 'y':
                        // y: year % 100 without leading zero; yy: year % 100 with leading zero; yyy and longer: the
                        // year with leading zeros to the token length.
                        int year = dateTime.Year;
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        if (tokenLen <= 2)
                        {
                            FormatDigits(result, year % 100, tokenLen);
                        }
                        else
                        {
                            FormatDigits(result, year, tokenLen);
                        }
                        bTimeOnly = false;
                        break;

                    case 'z':
                        tokenLen = ParseRepeatPattern(format, i, ch);
                        FormatCustomizedTimeZone(dateTime, offset, tokenLen, bTimeOnly, result);
                        break;

                    case 'K':
                        tokenLen = 1;
                        FormatCustomizedRoundripTimeZone(dateTime, offset, result);
                        break;

                    case ':':
                        result.Append(dtfi.TimeSeparator);
                        tokenLen = 1;
                        break;

                    case '/':
                        result.Append(dtfi.DateSeparator);
                        tokenLen = 1;
                        break;

                    case '\'':
                    case '\"':
                        tokenLen = ParseQuoteString(format, i, result);
                        break;

                    case '%':
                        // "%d" formats the single pattern character d; "%%" and a final '%' are invalid.
                        nextChar = ParseNextChar(format, i);
                        if (nextChar >= 0 && nextChar != '%')
                        {
                            FormatCustomized(dateTime, new string((char)nextChar, 1), dtfi, offset, result);
                            tokenLen = 2;
                        }
                        else
                        {
                            throw new FormatException(SR.Format_InvalidString);
                        }
                        break;

                    case '\\':
                        // Escaped character: "\d" inserts the character 'd'.
                        nextChar = ParseNextChar(format, i);
                        if (nextChar >= 0)
                        {
                            result.Append((char)nextChar);
                            tokenLen = 2;
                        }
                        else
                        {
                            throw new FormatException(SR.Format_InvalidString);
                        }
                        break;

                    default:
                        result.Append(ch);
                        tokenLen = 1;
                        break;
                }
                i += tokenLen;
            }
        }

        // The 'z' family of formats, the offset from UTC, e.g. "-07:30".
        private static void FormatCustomizedTimeZone(DateTime dateTime, TimeSpan offset, int tokenLen, bool timeOnly, StringBuilder result)
        {
            if (offset.Ticks == NullOffset)
            {
                // No offset: the instance is a DateTime and the output is the local time zone's offset.
                if (timeOnly && dateTime.Ticks < TimeSpan.TicksPerDay)
                {
                    // A time-only value uses the current offset rather than the one of 0001-01-01.
                    offset = DateTime.LocalUtcOffset(DateTime.Now);
                }
                else if (dateTime.Kind == DateTimeKind.Utc)
                {
                    offset = TimeSpan.Zero;
                }
                else
                {
                    offset = DateTime.LocalUtcOffset(dateTime);
                }
            }

            if (offset.Ticks >= 0)
            {
                result.Append('+');
            }
            else
            {
                result.Append('-');
                offset = offset.Negate();
            }

            if (tokenLen <= 1)
            {
                // 'z' format e.g "-7"
                FormatDigits(result, offset.Hours, 1);
            }
            else if (tokenLen == 2)
            {
                // 'zz' format e.g "-07"
                FormatDigits(result, offset.Hours, 2);
            }
            else
            {
                FormatDigits(result, offset.Hours, 2);
                result.Append(':');
                FormatDigits(result, offset.Minutes, 2);
            }
        }

        // The 'K' format, which round-trips the kind of a DateTime and the offset of a DateTimeOffset.
        private static void FormatCustomizedRoundripTimeZone(DateTime dateTime, TimeSpan offset, StringBuilder result)
        {
            if (offset.Ticks == NullOffset)
            {
                switch (dateTime.Kind)
                {
                    case DateTimeKind.Local:
                        offset = DateTime.LocalUtcOffset(dateTime);
                        break;
                    case DateTimeKind.Utc:
                        result.Append('Z');
                        return;
                    default:
                        return;
                }
            }
            if (offset.Ticks >= 0)
            {
                result.Append('+');
            }
            else
            {
                result.Append('-');
                offset = offset.Negate();
            }

            FormatDigits(result, offset.Hours, 2);
            result.Append(':');
            FormatDigits(result, offset.Minutes, 2);
        }

        internal static string ExpandStandardFormatToCustomPattern(char format, DateTimeFormatInfo dtfi)
        {
            switch (format)
            {
                case 'd': return dtfi.ShortDatePattern;
                case 'D': return dtfi.LongDatePattern;
                case 'f': return dtfi.LongDatePattern + " " + dtfi.ShortTimePattern;
                case 'F': return dtfi.FullDateTimePattern;
                case 'g': return dtfi.GeneralShortTimePattern;
                case 'G': return dtfi.GeneralLongTimePattern;
                case 'm':
                case 'M': return dtfi.MonthDayPattern;
                case 'o':
                case 'O': return RoundtripFormat;
                case 'r':
                case 'R': return dtfi.RFC1123Pattern;
                case 's': return dtfi.SortableDateTimePattern;
                case 't': return dtfi.ShortTimePattern;
                case 'T': return dtfi.LongTimePattern;
                case 'u': return dtfi.UniversalSortableDateTimePattern;
                case 'U': return dtfi.FullDateTimePattern;
                case 'y':
                case 'Y': return dtfi.YearMonthPattern;
                default: throw new FormatException(SR.Format_InvalidString);
            }
        }

        internal static string Format(DateTime dateTime, string format, IFormatProvider provider) =>
            Format(dateTime, format, provider, new TimeSpan(NullOffset));

        internal static string Format(DateTime dateTime, string format, IFormatProvider provider, TimeSpan offset)
        {
            DateTimeFormatInfo dtfi;

            if (string.IsNullOrEmpty(format))
            {
                // The only DateTimeFormatInfo is the invariant one: its "G" pattern, followed by " zzz" for a
                // DateTimeOffset (FormatInvariantG in .NET).
                dtfi = DateTimeFormatInfo.GetInstance(provider);
                format = offset.Ticks == NullOffset ? dtfi.GeneralLongTimePattern : dtfi.GeneralLongTimePattern + " zzz";
            }
            else if (format.Length == 1)
            {
                switch (format[0])
                {
                    case 'o':
                    case 'O':
                        dtfi = DateTimeFormatInfo.InvariantInfo;
                        format = RoundtripFormat;
                        break;

                    case 'r':
                    case 'R':
                    case 'u':
                        // Both are UTC: a DateTimeOffset is converted, a DateTime is formatted as it is.
                        if (offset.Ticks != NullOffset)
                        {
                            dateTime -= offset;
                        }
                        dtfi = DateTimeFormatInfo.InvariantInfo;
                        format = ExpandStandardFormatToCustomPattern(format[0], dtfi);
                        offset = new TimeSpan(NullOffset);
                        break;

                    case 's':
                        dtfi = DateTimeFormatInfo.InvariantInfo;
                        format = dtfi.SortableDateTimePattern;
                        break;

                    case 'U':
                        if (offset.Ticks != NullOffset)
                        {
                            // This format is not supported by DateTimeOffset.
                            throw new FormatException(SR.Format_InvalidString);
                        }
                        dtfi = DateTimeFormatInfo.GetInstance(provider);
                        dateTime = dateTime.ToUniversalTime();
                        format = dtfi.FullDateTimePattern;
                        break;

                    default:
                        dtfi = DateTimeFormatInfo.GetInstance(provider);
                        format = ExpandStandardFormatToCustomPattern(format[0], dtfi);
                        break;
                }
            }
            else
            {
                dtfi = DateTimeFormatInfo.GetInstance(provider);
            }

            StringBuilder result = new StringBuilder(format.Length + 16);
            FormatCustomized(dateTime, format, dtfi, offset, result);
            return result.ToString();
        }
    }
}
