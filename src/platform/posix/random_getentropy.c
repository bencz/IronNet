/*
 * IronNet CLR Interpreter
 * random_getentropy.c - Secure random bytes through getentropy (POSIX.1-2024; glibc, musl, BSD, macOS); chosen by the
 * build
 */

#include "iron/platform.h"
#include <unistd.h>

/* getentropy fills at most 256 bytes per call. */
#define GETENTROPY_MAX 256u

iron_bool iron_platform_random_bytes(void *buffer, iron_size count)
{
    iron_u8 *cursor = (iron_u8 *)buffer;

    while (count != 0) {
        iron_size chunk = count < GETENTROPY_MAX ? count : GETENTROPY_MAX;

        if (getentropy(cursor, chunk) != 0) {
            return IRON_FALSE;
        }
        cursor += chunk;
        count -= chunk;
    }
    return IRON_TRUE;
}
