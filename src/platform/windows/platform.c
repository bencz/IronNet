/*
 * IronNet CLR Interpreter
 * platform.c - Native memory, errors, clocks and system information on Windows
 */

#include <windows.h>
#include <bcrypt.h>
#include "iron/platform.h"
#include "../backend.h"
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>

/* .NET ticks at the FILETIME epoch, 1601-01-01T00:00:00Z. */
#define IRON_FILETIME_EPOCH_TICKS 504911232000000000LL

#define IRON_SECONDS_PER_DAY 86400

void *iron_platform_alloc_hglobal(iron_size size)
{
    SIZE_T allocation_size;

    allocation_size = size == 0 ? 1 : (SIZE_T)size;
    return (void *)LocalAlloc(LMEM_FIXED, allocation_size);
}

void iron_platform_free_hglobal(void *memory)
{
    if (memory) {
        (void)LocalFree((HLOCAL)memory);
    }
}

iron_i32 iron_platform_get_last_error(void)
{
    return (iron_i32)GetLastError();
}

iron_u32 iron_platform_query_page_size(void)
{
    SYSTEM_INFO system_info;

    GetSystemInfo(&system_info);
    return (iron_u32)system_info.dwPageSize;
}

/* How many times iron_platform_reserve looks for an aligned free range before it gives up. */
#define IRON_RESERVE_ATTEMPTS 8

/* VirtualFree releases only a whole reservation from its base, so an aligned one cannot be trimmed out of a larger
 * reservation: a larger one shows where an aligned range is free, is released, and the aligned range is reserved in
 * its place. Another thread can take the range in between, hence the attempts. Reservations start at multiples of the
 * allocation granularity. */
void *iron_platform_reserve(iron_size size, iron_size alignment)
{
    SYSTEM_INFO system_info;
    iron_size granularity;
    int attempt;

    GetSystemInfo(&system_info);
    granularity = (iron_size)system_info.dwAllocationGranularity;
    if (size == 0 || size % (iron_size)system_info.dwPageSize != 0 || alignment == 0 || (alignment & (alignment - 1)) != 0) {
        return NULL;
    }
    if (alignment <= granularity) {
        return VirtualAlloc(NULL, (SIZE_T)size, MEM_RESERVE, PAGE_NOACCESS);
    }
    if (size > (iron_size)SIZE_MAX - (alignment - granularity)) {
        return NULL;
    }
    for (attempt = 0; attempt < IRON_RESERVE_ATTEMPTS; attempt++) {
        char *probe = (char *)VirtualAlloc(NULL, (SIZE_T)(size + (alignment - granularity)), MEM_RESERVE, PAGE_NOACCESS);
        char *start;
        void *result;

        if (!probe) {
            return NULL;
        }
        start = probe + ((alignment - (iron_size)((ULONG_PTR)probe & (alignment - 1))) & (alignment - 1));
        (void)VirtualFree(probe, 0, MEM_RELEASE);
        result = VirtualAlloc(start, (SIZE_T)size, MEM_RESERVE, PAGE_NOACCESS);
        if (result) {
            return result;
        }
    }
    return NULL;
}

/* MEM_COMMIT guarantees that committed pages read as zero when first accessed (VirtualAlloc). */
iron_bool iron_platform_commit(void *memory, iron_size size)
{
    return memory && size != 0 && VirtualAlloc(memory, (SIZE_T)size, MEM_COMMIT, PAGE_READWRITE) != NULL;
}

iron_bool iron_platform_decommit(void *memory, iron_size size)
{
    return memory && size != 0 && VirtualFree(memory, (SIZE_T)size, MEM_DECOMMIT) != 0;
}

void iron_platform_release(void *memory, iron_size size)
{
    (void)size;
    if (memory) {
        (void)VirtualFree(memory, 0, MEM_RELEASE);
    }
}

static void calendar_from_systemtime(const SYSTEMTIME *source, iron_calendar_time_t *result)
{
    result->year = (iron_i32)source->wYear;
    result->month = (iron_i32)source->wMonth;
    result->day = (iron_i32)source->wDay;
    result->hour = (iron_i32)source->wHour;
    result->minute = (iron_i32)source->wMinute;
    result->second = (iron_i32)source->wSecond;
}

iron_bool iron_platform_get_local_time(iron_calendar_time_t *result)
{
    SYSTEMTIME local_time;

    if (!result) {
        return IRON_FALSE;
    }

    GetLocalTime(&local_time);
    calendar_from_systemtime(&local_time, result);
    return IRON_TRUE;
}

iron_bool iron_platform_get_utc_ticks(iron_i64 *result)
{
    FILETIME file_time;
    ULARGE_INTEGER ticks_since_1601;

    if (!result) {
        return IRON_FALSE;
    }

    GetSystemTimeAsFileTime(&file_time);
    ticks_since_1601.LowPart = file_time.dwLowDateTime;
    ticks_since_1601.HighPart = file_time.dwHighDateTime;
    *result = (iron_i64)ticks_since_1601.QuadPart + IRON_FILETIME_EPOCH_TICKS;
    return IRON_TRUE;
}

iron_bool iron_platform_get_local_ticks(iron_i64 *result)
{
    SYSTEMTIME local_time;
    iron_calendar_time_t calendar;

    if (!result) {
        return IRON_FALSE;
    }

    GetLocalTime(&local_time);
    calendar_from_systemtime(&local_time, &calendar);
    return iron_calendar_to_ticks(&calendar, (iron_i32)local_time.wMilliseconds * 1000000, result);
}

/* FILETIME counts 100 ns units from 1601-01-01T00:00:00Z, and a local time must not fall before it either: an instant
 * before 1601-01-02T00:00:00Z takes the offset of that instant. */
iron_bool iron_platform_local_utc_offset(iron_i64 unix_seconds_utc, iron_i32 *offset_seconds, iron_bool *is_dst)
{
    DYNAMIC_TIME_ZONE_INFORMATION zone;
    TIME_ZONE_INFORMATION year_rules;
    ULARGE_INTEGER utc_ticks;
    ULARGE_INTEGER local_ticks;
    FILETIME utc_file_time;
    FILETIME local_file_time;
    SYSTEMTIME utc_time;
    SYSTEMTIME local_time;
    iron_i64 seconds_since_1601;
    iron_i32 offset;

    if (!offset_seconds || !is_dst) {
        return IRON_FALSE;
    }
    seconds_since_1601 = unix_seconds_utc + (IRON_UNIX_EPOCH_TICKS - IRON_FILETIME_EPOCH_TICKS) / IRON_TICKS_PER_SECOND;
    if (seconds_since_1601 < IRON_SECONDS_PER_DAY) {
        seconds_since_1601 = IRON_SECONDS_PER_DAY;
    }
    utc_ticks.QuadPart = (ULONGLONG)seconds_since_1601 * (ULONGLONG)IRON_TICKS_PER_SECOND;
    utc_file_time.dwLowDateTime = utc_ticks.LowPart;
    utc_file_time.dwHighDateTime = utc_ticks.HighPart;
    if (GetDynamicTimeZoneInformation(&zone) == TIME_ZONE_ID_INVALID || !FileTimeToSystemTime(&utc_file_time, &utc_time) ||
        !SystemTimeToTzSpecificLocalTimeEx(&zone, &utc_time, &local_time) || !SystemTimeToFileTime(&local_time, &local_file_time) ||
        !GetTimeZoneInformationForYear(local_time.wYear, &zone, &year_rules)) {
        return IRON_FALSE;
    }
    local_ticks.LowPart = local_file_time.dwLowDateTime;
    local_ticks.HighPart = local_file_time.dwHighDateTime;
    offset = (iron_i32)(((iron_i64)local_ticks.QuadPart - (iron_i64)utc_ticks.QuadPart) / IRON_TICKS_PER_SECOND);
    /* Bias, StandardBias and DaylightBias are minutes with UTC = local time + bias. */
    *is_dst = year_rules.DaylightDate.wMonth != 0 && year_rules.DaylightBias != year_rules.StandardBias &&
              offset == -(iron_i32)(year_rules.Bias + year_rules.DaylightBias) * 60;
    *offset_seconds = offset;
    return IRON_TRUE;
}

void iron_platform_debug_log(const char *utf8, iron_size length)
{
    wchar_t *message;
    int units;

    if (!utf8 || length > (iron_size)INT_MAX) {
        return;
    }
    if (length == 0) {
        OutputDebugStringW(L"");
        return;
    }
    units = MultiByteToWideChar(CP_UTF8, 0, utf8, (int)length, NULL, 0);
    if (units <= 0) {
        return;
    }
    message = (wchar_t *)malloc(((size_t)units + 1) * sizeof(wchar_t));
    if (!message) {
        return;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, (int)length, message, units) == units) {
        message[units] = L'\0';
        OutputDebugStringW(message);
    }
    free(message);
}

iron_u64 iron_platform_monotonic_milliseconds(void)
{
    return (iron_u64)GetTickCount64();
}

iron_bool iron_platform_random_bytes(void *buffer, iron_size count)
{
    PUCHAR cursor = (PUCHAR)buffer;

    /* BCryptGenRandom takes a ULONG count. */
    while (count != 0) {
        ULONG chunk = count < (iron_size)0x7FFFFFFFu ? (ULONG)count : 0x7FFFFFFFu;

        if (!BCRYPT_SUCCESS(BCryptGenRandom(NULL, cursor, chunk, BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
            return IRON_FALSE;
        }
        cursor += chunk;
        count -= chunk;
    }
    return IRON_TRUE;
}

iron_size iron_platform_get_current_directory(char *buffer, iron_size size)
{
    DWORD wide_length;
    WCHAR *wide;
    int utf8_length;
    iron_size result;

    if (!buffer || size == 0) {
        return 0;
    }
    wide_length = GetCurrentDirectoryW(0, NULL);
    if (wide_length == 0) {
        return 0;
    }
    wide = (WCHAR *)malloc((size_t)wide_length * sizeof(WCHAR));
    if (!wide) {
        return 0;
    }
    result = 0;
    if (GetCurrentDirectoryW(wide_length, wide) != 0) {
        utf8_length = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
        if (utf8_length > 0 && (iron_size)utf8_length > size) {
            result = (iron_size)utf8_length;
        } else if (utf8_length > 0 && WideCharToMultiByte(CP_UTF8, 0, wide, -1, buffer, (int)size, NULL, NULL) > 0) {
            result = (iron_size)utf8_length - 1;
        }
    }
    free(wide);
    return result;
}
