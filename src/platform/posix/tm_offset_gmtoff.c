/*
 * IronNet CLR Interpreter
 * tm_offset_gmtoff.c - UTC offset from struct tm's tm_gmtoff (glibc, musl, BSD, macOS); chosen by the build
 */

#include "tm_offset.h"

iron_bool iron_posix_tm_utc_offset(const struct tm *local, time_t utc, iron_i32 *offset_seconds)
{
    (void)utc;
    *offset_seconds = (iron_i32)local->tm_gmtoff;
    return IRON_TRUE;
}
