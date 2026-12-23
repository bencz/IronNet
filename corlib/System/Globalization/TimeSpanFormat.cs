// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Globalization/TimeSpanFormat.cs
// (adapted for IronNet: formats into a StringBuilder instead of a span builder; the FormatLiterals used by parsing are
// left out with TimeSpan parsing).

using System.Text;

namespace System.Globalization
{
    internal static class TimeSpanFormat
    {
        internal enum StandardFormat
        {
            C,
            G,
            g
        }

        internal static string Format(TimeSpan value, string format, IFormatProvider formatProvider)
        {
            if (string.IsNullOrEmpty(format))
            {
                return FormatC(value); // formatProvider ignored, as "c" is invariant
            }

            if (format.Length == 1)
            {
                char c = format[0];

                if (c == 'c' || (c | 0x20) == 't')
                {
                    return FormatC(value);
                }

                if ((c | 0x20) == 'g')
                {
                    return FormatStandard(value, c == 'G' ? StandardFormat.G : StandardFormat.g, DateTimeFormatInfo.GetInstance(formatProvider).DecimalSeparator);
                }

                throw new FormatException(SR.Format_InvalidString);
            }

            StringBuilder result = new StringBuilder(format.Length + 16);
            FormatCustomized(value, format, DateTimeFormatInfo.GetInstance(formatProvider), result);
            return result.ToString();
        }

        internal static string FormatC(TimeSpan value) => FormatStandard(value, StandardFormat.C, null);

        // "c": [-][d.]hh:mm:ss[.fffffff]; "G": [-]d:hh:mm:ss.fffffff; "g": [-][d:]h:mm:ss[.FFFFFFF]. The fraction
        // separator of "g" and "G" is the decimal separator of the provider.
        private static string FormatStandard(TimeSpan value, StandardFormat format, string decimalSeparator)
        {
            uint fraction;
            ulong totalSecondsRemaining;
            long ticks = value.Ticks;
            if (ticks < 0)
            {
                ticks = -ticks;
            }
            if (ticks < 0)
            {
                // -TimeSpan.MinValue.Ticks overflows: the magnitude of long.MinValue ticks.
                fraction = 4775808;
                totalSecondsRemaining = 922337203685;
            }
            else
            {
                totalSecondsRemaining = (ulong)ticks / TimeSpan.TicksPerSecond;
                fraction = (uint)((ulong)ticks % TimeSpan.TicksPerSecond);
            }

            int fractionDigits = 0;
            switch (format)
            {
                case StandardFormat.C:
                    if (fraction != 0)
                    {
                        fractionDigits = DateTimeFormat.MaxSecondsFractionDigits;
                    }
                    break;

                case StandardFormat.G:
                    fractionDigits = DateTimeFormat.MaxSecondsFractionDigits;
                    break;

                default:
                    if (fraction != 0)
                    {
                        fractionDigits = DateTimeFormat.MaxSecondsFractionDigits;
                        while (fraction % 10 == 0)
                        {
                            fraction /= 10;
                            fractionDigits--;
                        }
                    }
                    break;
            }

            ulong seconds = totalSecondsRemaining % 60;
            ulong totalMinutesRemaining = totalSecondsRemaining / 60;
            ulong minutes = totalMinutesRemaining % 60;
            ulong totalHoursRemaining = totalMinutesRemaining / 60;
            uint hours = (uint)(totalHoursRemaining % 24);
            uint days = (uint)(totalHoursRemaining / 24);

            StringBuilder result = new StringBuilder(26);
            if (value.Ticks < 0)
            {
                result.Append('-');
            }

            if (days > 0 || format == StandardFormat.G)
            {
                result.Append(Number.UInt32ToDecStr(days));
                result.Append(format == StandardFormat.C ? '.' : ':');
            }

            result.Append(Number.UInt32ToDecStr(hours, format == StandardFormat.g ? 1 : 2));
            result.Append(':');
            result.Append(Number.UInt32ToDecStr((uint)minutes, 2));
            result.Append(':');
            result.Append(Number.UInt32ToDecStr((uint)seconds, 2));

            if (fractionDigits != 0)
            {
                if (format == StandardFormat.C)
                {
                    result.Append('.');
                }
                else
                {
                    result.Append(decimalSeparator);
                }
                result.Append(Number.UInt32ToDecStr(fraction, fractionDigits));
            }

            return result.ToString();
        }

        private static void FormatCustomized(TimeSpan value, string format, DateTimeFormatInfo dtfi, StringBuilder result)
        {
            int day = (int)(value.Ticks / TimeSpan.TicksPerDay);
            long time = value.Ticks % TimeSpan.TicksPerDay;

            if (value.Ticks < 0)
            {
                day = -day;
                time = -time;
            }
            int hours = (int)(time / TimeSpan.TicksPerHour % 24);
            int minutes = (int)(time / TimeSpan.TicksPerMinute % 60);
            int seconds = (int)(time / TimeSpan.TicksPerSecond % 60);
            int fraction = (int)(time % TimeSpan.TicksPerSecond);

            int tmp;
            int i = 0;
            int tokenLen;

            while (i < format.Length)
            {
                char ch = format[i];
                int nextChar;
                switch (ch)
                {
                    case 'h':
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > 2)
                        {
                            goto default;
                        }
                        DateTimeFormat.FormatDigits(result, hours, tokenLen);
                        break;

                    case 'm':
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > 2)
                        {
                            goto default;
                        }
                        DateTimeFormat.FormatDigits(result, minutes, tokenLen);
                        break;

                    case 's':
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > 2)
                        {
                            goto default;
                        }
                        DateTimeFormat.FormatDigits(result, seconds, tokenLen);
                        break;

                    case 'f':
                        // The "f" family of tokens is case-sensitive: "f" is the fixed number of fraction digits.
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > DateTimeFormat.MaxSecondsFractionDigits)
                        {
                            goto default;
                        }

                        tmp = fraction;
                        tmp /= DateTimeFormat.Pow10UpToMaxFractionDigits(DateTimeFormat.MaxSecondsFractionDigits - tokenLen);
                        DateTimeFormat.FormatDigits(result, tmp, tokenLen);
                        break;

                    case 'F':
                        // "F" is up to that many fraction digits, without trailing zeros.
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > DateTimeFormat.MaxSecondsFractionDigits)
                        {
                            goto default;
                        }

                        tmp = fraction;
                        tmp /= DateTimeFormat.Pow10UpToMaxFractionDigits(DateTimeFormat.MaxSecondsFractionDigits - tokenLen);
                        int effectiveDigits = tokenLen;
                        while (effectiveDigits > 0)
                        {
                            if (tmp % 10 == 0)
                            {
                                tmp /= 10;
                                effectiveDigits--;
                            }
                            else
                            {
                                break;
                            }
                        }
                        if (effectiveDigits > 0)
                        {
                            DateTimeFormat.FormatDigits(result, tmp, effectiveDigits);
                        }
                        break;

                    case 'd':
                        // The days, with at least tokenLen (at most 8) digits.
                        tokenLen = DateTimeFormat.ParseRepeatPattern(format, i, ch);
                        if (tokenLen > 8)
                        {
                            goto default;
                        }

                        DateTimeFormat.FormatDigits(result, day, tokenLen);
                        break;

                    case '\'':
                    case '\"':
                        tokenLen = DateTimeFormat.ParseQuoteString(format, i, result);
                        break;

                    case '%':
                        // "%" quotes a single pattern character: "%h" is the hours without a leading zero.
                        nextChar = DateTimeFormat.ParseNextChar(format, i);
                        if (nextChar >= 0 && nextChar != '%')
                        {
                            FormatCustomized(value, new string((char)nextChar, 1), dtfi, result);
                            tokenLen = 2;
                        }
                        else
                        {
                            goto default;
                        }
                        break;

                    case '\\':
                        // "\" escapes the next character: "\d" inserts 'd'.
                        nextChar = DateTimeFormat.ParseNextChar(format, i);
                        if (nextChar >= 0)
                        {
                            result.Append((char)nextChar);
                            tokenLen = 2;
                        }
                        else
                        {
                            goto default;
                        }
                        break;

                    default:
                        // Every other character must be quoted or escaped in a TimeSpan format.
                        throw new FormatException(SR.Format_InvalidString);
                }
                i += tokenLen;
            }
        }
    }
}
