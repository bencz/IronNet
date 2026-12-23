/*
 * IronNet CLR Interpreter
 * tm_offset.h - The UTC offset of a broken-down local time; the build picks the implementation (tm_offset_*.c)
 */

#ifndef IRON_PLATFORM_POSIX_TM_OFFSET_H
#define IRON_PLATFORM_POSIX_TM_OFFSET_H

#include "iron/platform.h"
#include <time.h>

/* Stores in offset_seconds local minus UTC for local, the localtime_r result for the instant utc. */
iron_bool iron_posix_tm_utc_offset(const struct tm *local, time_t utc, iron_i32 *offset_seconds);

#endif /* IRON_PLATFORM_POSIX_TM_OFFSET_H */
