/*
 * IronNet CLR Interpreter
 * platform.h - Fixed-width types, byte-order-independent memory access and the platform service API
 *
 * Nothing here depends on the compiler or the operating system. The build selects the backends: iron/export.h
 * (generated), iron/compiler.h and iron/atomic.h (src/platform/<compiler>), iron/thread_types.h (src/platform/<os>).
 */

#ifndef IRON_PLATFORM_H
#define IRON_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "iron/export.h"
#include "iron/compiler.h"

typedef int8_t    iron_i8;
typedef uint8_t   iron_u8;
typedef int16_t   iron_i16;
typedef uint16_t  iron_u16;
typedef int32_t   iron_i32;
typedef uint32_t  iron_u32;
typedef int64_t   iron_i64;
typedef uint64_t  iron_u64;
typedef size_t    iron_size;
typedef ptrdiff_t iron_ptrdiff;
typedef float     iron_f32;
typedef double    iron_f64;

typedef bool iron_bool;
#define IRON_TRUE  true
#define IRON_FALSE false

_Static_assert(sizeof(void *) == 4 || sizeof(void *) == 8, "IronNet requires 32-bit or 64-bit pointers");
_Static_assert(sizeof(iron_f32) == 4 && sizeof(iron_f64) == 8, "IronNet requires IEEE 754 binary32 and binary64");

typedef enum iron_endian {
    IRON_ENDIAN_LITTLE = 0,
    IRON_ENDIAN_BIG    = 1
} iron_endian_t;

/* The host's byte order. The optimizer folds it to a constant, so hot paths may call it; iron_detect_endian exports
 * the same rule. */
static inline iron_endian_t iron_host_endian(void)
{
    const iron_u32 test = 0x01020304;
    iron_u8 first;

    memcpy(&first, &test, sizeof(first));
    return first == 0x04 ? IRON_ENDIAN_LITTLE : IRON_ENDIAN_BIG;
}

IRON_API iron_endian_t iron_detect_endian(void);

/* Little-endian access to unaligned memory, the only way data read from an assembly is decoded. They assemble the
 * value byte by byte, so they are correct on every byte order and alignment; compilers turn them into one load or
 * store where the target allows it. */
static inline iron_u16 iron_read_u16_le(const void *ptr)
{
    const iron_u8 *p = (const iron_u8 *)ptr;
    return (iron_u16)(p[0] | (p[1] << 8));
}

static inline iron_u32 iron_read_u32_le(const void *ptr)
{
    const iron_u8 *p = (const iron_u8 *)ptr;
    return (iron_u32)p[0] | ((iron_u32)p[1] << 8) | ((iron_u32)p[2] << 16) | ((iron_u32)p[3] << 24);
}

static inline iron_u64 iron_read_u64_le(const void *ptr)
{
    const iron_u8 *p = (const iron_u8 *)ptr;
    return (iron_u64)iron_read_u32_le(p) | ((iron_u64)iron_read_u32_le(p + 4) << 32);
}

static inline iron_i32 iron_read_i32_le(const void *ptr)
{
    return (iron_i32)iron_read_u32_le(ptr);
}

static inline iron_i64 iron_read_i64_le(const void *ptr)
{
    return (iron_i64)iron_read_u64_le(ptr);
}

static inline iron_f32 iron_read_f32_le(const void *ptr)
{
    iron_u32 bits = iron_read_u32_le(ptr);
    iron_f32 value;

    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline iron_f64 iron_read_f64_le(const void *ptr)
{
    iron_u64 bits = iron_read_u64_le(ptr);
    iron_f64 value;

    memcpy(&value, &bits, sizeof(value));
    return value;
}

static inline void iron_write_u16_le(void *ptr, iron_u16 value)
{
    iron_u8 *p = (iron_u8 *)ptr;

    p[0] = (iron_u8)value;
    p[1] = (iron_u8)(value >> 8);
}

static inline void iron_write_u32_le(void *ptr, iron_u32 value)
{
    iron_u8 *p = (iron_u8 *)ptr;

    p[0] = (iron_u8)value;
    p[1] = (iron_u8)(value >> 8);
    p[2] = (iron_u8)(value >> 16);
    p[3] = (iron_u8)(value >> 24);
}

static inline void iron_write_u64_le(void *ptr, iron_u64 value)
{
    iron_u8 *p = (iron_u8 *)ptr;

    iron_write_u32_le(p, (iron_u32)value);
    iron_write_u32_le(p + 4, (iron_u32)(value >> 32));
}

typedef struct iron_platform_info {
    iron_endian_t endianness;
    iron_u32 word_size;              /* bits */
    iron_u32 ptr_size;               /* bytes */
    iron_u32 page_size;              /* bytes; 4096 when the operating system does not say */
} iron_platform_info_t;

typedef struct iron_calendar_time {
    iron_i32 year;
    iron_i32 month;
    iron_i32 day;
    iron_i32 hour;
    iron_i32 minute;
    iron_i32 second;
} iron_calendar_time_t;

IRON_API void iron_get_platform_info(iron_platform_info_t *info);
IRON_API iron_bool iron_platform_get_local_time(iron_calendar_time_t *result);
IRON_API iron_bool iron_platform_get_utc_ticks(iron_i64 *result);
IRON_API iron_bool iron_platform_get_local_ticks(iron_i64 *result);
IRON_API iron_u64 iron_platform_monotonic_milliseconds(void);
/* The offset of the local time zone from UTC at the instant unix_seconds_utc (seconds since 1970-01-01T00:00:00Z):
 * offset_seconds is local time minus UTC, is_dst whether daylight saving time is in effect then. It follows the zone's
 * rules for that instant, past and future, as the operating system knows them. An instant the system cannot represent
 * (before 1901 or after 2038 with a 32-bit time_t, before 1601-01-02 on Windows) takes the offset of the nearest instant it
 * can. IRON_FALSE when the system cannot convert the instant; the outputs are then unchanged. */
/* Writes length bytes of UTF-8 text where .NET writes System.Diagnostics.Debug output when no debugger listens: the
 * system log at LOG_DEBUG on POSIX (syslog), OutputDebugStringW on Windows. The text is written as one message, with
 * no newline added; nothing happens when the system has no such sink or the text cannot be converted. */
IRON_API void iron_platform_debug_log(const char *utf8, iron_size length);
IRON_API iron_bool iron_platform_local_utc_offset(iron_i64 unix_seconds_utc, iron_i32 *offset_seconds, iron_bool *is_dst);
/* Fills buffer with count bytes from the operating system's cryptographically secure random generator (seeds such as
 * the string hash key); IRON_FALSE when the system cannot provide them. */
IRON_API iron_bool iron_platform_random_bytes(void *buffer, iron_size count);
IRON_API void *iron_platform_alloc_hglobal(iron_size size);
IRON_API void iron_platform_free_hglobal(void *memory);
IRON_API iron_i32 iron_platform_get_last_error(void);

/* Virtual memory for the collector's heap (design/gc.md section 4.1). iron_platform_reserve reserves size bytes of
 * address space, a multiple of the page size, starting at a multiple of alignment (a power of two), with no memory
 * behind it; NULL when the arguments are invalid or the space is not available. iron_platform_commit makes a
 * page-aligned range of a reservation that is not committed readable and writable, and that range then reads as zero,
 * also after a decommit. iron_platform_decommit gives a committed range's memory back to the system; on IRON_FALSE the
 * range is in an unknown state and may only be released with its reservation. iron_platform_release frees a whole
 * reservation: memory is what iron_platform_reserve returned and size what it was given. */
IRON_API void *iron_platform_reserve(iron_size size, iron_size alignment);
IRON_API iron_bool iron_platform_commit(void *memory, iron_size size);
IRON_API iron_bool iron_platform_decommit(void *memory, iron_size size);
IRON_API void iron_platform_release(void *memory, iron_size size);

/* Writes the current working directory as NUL-terminated UTF-8 and returns its length. A result >= size means the
 * buffer is too small (retry with at least result + 1 bytes); 0 means the directory cannot be read. */
IRON_API iron_size iron_platform_get_current_directory(char *buffer, iron_size size);

#endif /* IRON_PLATFORM_H */
