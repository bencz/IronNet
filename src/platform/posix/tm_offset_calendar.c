/*
 * IronNet CLR Interpreter
 * tm_offset_calendar.c - UTC offset as the difference between the local and the UTC broken-down time of an instant, for
 * systems whose struct tm has no tm_gmtoff; chosen by the build
 */

#include "tm_offset.h"

#define IRON_SECONDS_PER_DAY 86400

iron_bool iron_posix_tm_utc_offset(const struct tm *local, time_t utc, iron_i32 *offset_seconds)
{
    struct tm universal;
    iron_i32 day_difference;

    if (!gmtime_r(&utc, &universal)) {
        return IRON_FALSE;
    }
    /* An offset is less than a day, so the local date is the UTC date or the day before or after it. */
    if (local->tm_year == universal.tm_year) {
        day_difference = local->tm_yday - universal.tm_yday;
    } else {
        day_difference = local->tm_year > universal.tm_year ? 1 : -1;
    }
    *offset_seconds = day_difference * IRON_SECONDS_PER_DAY + (local->tm_hour - universal.tm_hour) * 3600 + (local->tm_min - universal.tm_min) * 60 +
                      (local->tm_sec - universal.tm_sec);
    return IRON_TRUE;
}
