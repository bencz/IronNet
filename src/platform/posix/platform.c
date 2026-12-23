/*
 * IronNet CLR Interpreter
 * platform.c - Native memory, errors, clocks and system information on POSIX systems
 */

#include "iron/platform.h"
#include "../backend.h"
#include "tm_offset.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

void *iron_platform_alloc_hglobal(iron_size size)
{
    return malloc(size == 0 ? 1 : size);
}

void iron_platform_free_hglobal(void *memory)
{
    free(memory);
}

iron_i32 iron_platform_get_last_error(void)
{
    return (iron_i32)errno;
}

iron_u32 iron_platform_query_page_size(void)
{
    long page_size;

    page_size = sysconf(_SC_PAGESIZE);
    return page_size > 0 ? (iron_u32)page_size : 0;
}

static void calendar_from_tm(const struct tm *source, iron_calendar_time_t *result)
{
    result->year = (iron_i32)source->tm_year + 1900;
    result->month = (iron_i32)source->tm_mon + 1;
    result->day = (iron_i32)source->tm_mday;
    result->hour = (iron_i32)source->tm_hour;
    result->minute = (iron_i32)source->tm_min;
    result->second = (iron_i32)source->tm_sec;
}

iron_bool iron_platform_get_local_time(iron_calendar_time_t *result)
{
    time_t now;
    struct tm local_time;

    if (!result) {
        return IRON_FALSE;
    }

    now = time(NULL);
    if (now == (time_t)-1 || !localtime_r(&now, &local_time)) {
        return IRON_FALSE;
    }

    calendar_from_tm(&local_time, result);
    return IRON_TRUE;
}

iron_bool iron_platform_get_utc_ticks(iron_i64 *result)
{
    struct timespec timestamp;

    if (!result || clock_gettime(CLOCK_REALTIME, &timestamp) != 0) {
        return IRON_FALSE;
    }

    *result = IRON_UNIX_EPOCH_TICKS + (iron_i64)timestamp.tv_sec * IRON_TICKS_PER_SECOND + (iron_i64)timestamp.tv_nsec / IRON_NANOSECONDS_PER_TICK;
    return IRON_TRUE;
}

iron_bool iron_platform_get_local_ticks(iron_i64 *result)
{
    struct timespec timestamp;
    struct tm local_time;
    iron_calendar_time_t calendar;

    if (!result || clock_gettime(CLOCK_REALTIME, &timestamp) != 0 || !localtime_r(&timestamp.tv_sec, &local_time)) {
        return IRON_FALSE;
    }

    calendar_from_tm(&local_time, &calendar);
    return iron_calendar_to_ticks(&calendar, (iron_i32)timestamp.tv_nsec, result);
}

/* An instant outside time_t (32-bit time_t ends in 1901 and 2038) takes the offset of the nearest instant time_t holds. */
iron_bool iron_platform_local_utc_offset(iron_i64 unix_seconds_utc, iron_i32 *offset_seconds, iron_bool *is_dst)
{
    struct tm local_time;
    time_t instant;

    if (!offset_seconds || !is_dst) {
        return IRON_FALSE;
    }
    if (sizeof(time_t) < sizeof(iron_i64)) {
        iron_i64 time_max = (iron_i64)(((iron_u64)1 << (sizeof(time_t) * 8 - ((time_t)-1 < 0 ? 1 : 0))) - 1);
        iron_i64 time_min = (time_t)-1 < 0 ? -time_max - 1 : 0;

        unix_seconds_utc = unix_seconds_utc > time_max ? time_max : unix_seconds_utc < time_min ? time_min : unix_seconds_utc;
    }
    instant = (time_t)unix_seconds_utc;
    if (!localtime_r(&instant, &local_time) || !iron_posix_tm_utc_offset(&local_time, instant, offset_seconds)) {
        return IRON_FALSE;
    }
    *is_dst = local_time.tm_isdst > 0;
    return IRON_TRUE;
}

iron_u64 iron_platform_monotonic_milliseconds(void)
{
    struct timespec timestamp;

    if (clock_gettime(CLOCK_MONOTONIC, &timestamp) != 0) {
        return 0;
    }
    return (iron_u64)timestamp.tv_sec * 1000u + (iron_u64)timestamp.tv_nsec / 1000000u;
}

iron_size iron_platform_get_current_directory(char *buffer, iron_size size)
{
    if (!buffer || size == 0) {
        return 0;
    }
    if (getcwd(buffer, size)) {
        return strlen(buffer);
    }
    return errno == ERANGE ? size : 0;
}
