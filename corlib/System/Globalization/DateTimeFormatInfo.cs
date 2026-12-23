// Licensed to the .NET Foundation under one or more agreements.
// The .NET Foundation licenses this file to you under the MIT license.
// Origin: https://github.com/dotnet/runtime, tag v10.0.0, src/libraries/System.Private.CoreLib/src/System/Globalization/DateTimeFormatInfo.cs
// (adapted for IronNet: only the read-only invariant instance exists, as globalization runs in invariant mode; its data
// is CultureData.Invariant and CalendarData.Invariant, and its calendar is the Gregorian one. The type stays internal
// until its public members, the Calendar types and the writable instances exist.)

namespace System.Globalization
{
    internal sealed class DateTimeFormatInfo : IFormatProvider
    {
        private static readonly DateTimeFormatInfo s_invariantInfo = new DateTimeFormatInfo();

        private static readonly string[] s_dayNames = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
        private static readonly string[] s_abbreviatedDayNames = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
        private static readonly string[] s_monthNames =
        {
            "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December", ""
        };
        private static readonly string[] s_abbreviatedMonthNames =
        {
            "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec", ""
        };

        private DateTimeFormatInfo()
        {
        }

        internal static DateTimeFormatInfo InvariantInfo => s_invariantInfo;

        internal static DateTimeFormatInfo CurrentInfo
        {
            get
            {
                CultureInfo culture = CultureInfo.CurrentCulture;
                if (culture.GetType() == typeof(CultureInfo))
                {
                    return s_invariantInfo;
                }
                return (DateTimeFormatInfo)culture.GetFormat(typeof(DateTimeFormatInfo));
            }
        }

        internal static DateTimeFormatInfo GetInstance(IFormatProvider provider)
        {
            if (provider == null)
            {
                return CurrentInfo;
            }
            if (provider.GetType() == typeof(CultureInfo))
            {
                return s_invariantInfo;
            }
            return provider as DateTimeFormatInfo ?? provider.GetFormat(typeof(DateTimeFormatInfo)) as DateTimeFormatInfo ?? CurrentInfo;
        }

        public object GetFormat(Type formatType)
        {
            return formatType == typeof(DateTimeFormatInfo) ? this : null;
        }

        internal string AMDesignator => "AM";
        internal string PMDesignator => "PM";
        internal string DateSeparator => "/";
        internal string TimeSeparator => ":";
        internal string DecimalSeparator => NumberFormatInfo.InvariantInfo.NumberDecimalSeparator;

        internal string ShortDatePattern => "MM/dd/yyyy";
        internal string LongDatePattern => "dddd, dd MMMM yyyy";
        internal string ShortTimePattern => "HH:mm";
        internal string LongTimePattern => "HH:mm:ss";
        internal string FullDateTimePattern => "dddd, dd MMMM yyyy HH:mm:ss";
        internal string GeneralShortTimePattern => "MM/dd/yyyy HH:mm";
        internal string GeneralLongTimePattern => "MM/dd/yyyy HH:mm:ss";
        internal string MonthDayPattern => "MMMM dd";
        internal string YearMonthPattern => "yyyy MMMM";
        internal string RFC1123Pattern => "ddd, dd MMM yyyy HH':'mm':'ss 'GMT'";
        internal string SortableDateTimePattern => "yyyy'-'MM'-'dd'T'HH':'mm':'ss";
        internal string UniversalSortableDateTimePattern => "yyyy'-'MM'-'dd HH':'mm':'ss'Z'";

        internal string GetDayName(DayOfWeek dayofweek) => s_dayNames[(int)dayofweek];

        internal string GetAbbreviatedDayName(DayOfWeek dayofweek) => s_abbreviatedDayNames[(int)dayofweek];

        internal string GetMonthName(int month) => s_monthNames[month - 1];

        internal string GetAbbreviatedMonthName(int month) => s_abbreviatedMonthNames[month - 1];

        // The Gregorian calendar has one era, A.D. (GregorianCalendar.ADEra).
        internal string GetEraName(int era) => "A.D.";
    }
}
