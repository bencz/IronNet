/*
 * IronNet CLR Interpreter
 * backend.h - Runtime-internal interface between portable code and the platform backends
 */

#ifndef IRON_PLATFORM_BACKEND_H
#define IRON_PLATFORM_BACKEND_H

#include "iron/platform.h"

/* .NET ticks are 100 ns units. */
#define IRON_TICKS_PER_SECOND 10000000LL
#define IRON_NANOSECONDS_PER_TICK 100

/* .NET ticks at the Unix epoch, 1970-01-01T00:00:00Z. */
#define IRON_UNIX_EPOCH_TICKS 621355968000000000LL

/* Size of a virtual memory page, queried from the operating system; 0 when unknown. */
iron_u32 iron_platform_query_page_size(void);

/* Converts a proleptic Gregorian date and time to .NET ticks (100 ns units since 0001-01-01). */
iron_bool iron_calendar_to_ticks(const iron_calendar_time_t *calendar, iron_i32 nanosecond, iron_i64 *ticks);

#endif /* IRON_PLATFORM_BACKEND_H */
