/*
 * IronNet CLR Interpreter
 * random_urandom.c - Secure random bytes read from /dev/urandom, for systems without getentropy; chosen by the build
 */

#include "iron/platform.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

iron_bool iron_platform_random_bytes(void *buffer, iron_size count)
{
    iron_u8 *cursor = (iron_u8 *)buffer;
    int descriptor;

    descriptor = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (descriptor < 0) {
        return IRON_FALSE;
    }
    while (count != 0) {
        ssize_t read_count = read(descriptor, cursor, count);

        if (read_count < 0 && errno == EINTR) {
            continue;
        }
        if (read_count <= 0) {
            (void)close(descriptor);
            return IRON_FALSE;
        }
        cursor += (iron_size)read_count;
        count -= (iron_size)read_count;
    }
    (void)close(descriptor);
    return IRON_TRUE;
}
