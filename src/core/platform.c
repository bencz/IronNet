/*
 * IronNet CLR Interpreter
 * platform.c - Portable platform services: byte order, platform information, calendar arithmetic
 */

#include "iron/platform.h"
#include "../platform/backend.h"
#include <string.h>

iron_endian_t iron_detect_endian(void)
{
    const iron_u32 test = 0x01020304;
    const iron_u8 *bytes = (const iron_u8 *)&test;
    return (bytes[0] == 0x04) ? IRON_ENDIAN_LITTLE : IRON_ENDIAN_BIG;
}

iron_bool iron_calendar_to_ticks(const iron_calendar_time_t *calendar, iron_i32 nanosecond, iron_i64 *ticks)
{
    static const iron_i32 days_to_month_365[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 };
    static const iron_i32 days_to_month_366[] = { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366 };
    const iron_i32 *days_to_month;
    iron_i32 previous_year;
    iron_i64 days;

    if (!calendar || !ticks || calendar->year < 1 || calendar->year > 9999 || calendar->month < 1 || calendar->month > 12 || calendar->day < 1 || calendar->hour < 0 ||
        calendar->hour > 23 || calendar->minute < 0 || calendar->minute > 59 || calendar->second < 0 || calendar->second > 59 || nanosecond < 0 ||
        nanosecond > 999999999) {
        return IRON_FALSE;
    }

    days_to_month = (calendar->year % 4 == 0 && (calendar->year % 100 != 0 || calendar->year % 400 == 0)) ? days_to_month_366 : days_to_month_365;
    if (calendar->day > days_to_month[calendar->month] - days_to_month[calendar->month - 1]) {
        return IRON_FALSE;
    }

    previous_year = calendar->year - 1;
    days = (iron_i64)previous_year * 365 + previous_year / 4 - previous_year / 100 + previous_year / 400 + days_to_month[calendar->month - 1] + calendar->day - 1;
    *ticks = (((days * 24 + calendar->hour) * 60 + calendar->minute) * 60 + calendar->second) * IRON_TICKS_PER_SECOND +
             nanosecond / IRON_NANOSECONDS_PER_TICK;
    return IRON_TRUE;
}

void iron_get_platform_info(iron_platform_info_t *info)
{
    iron_u32 page_size;

    if (!info) {
        return;
    }
    info->endianness = iron_detect_endian();
    info->word_size = (iron_u32)(sizeof(void *) * 8);
    info->ptr_size = (iron_u32)sizeof(void *);
    page_size = iron_platform_query_page_size();
    info->page_size = page_size != 0 ? page_size : 4096;
}
