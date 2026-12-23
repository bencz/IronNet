/*
 * IronNet CLR Interpreter
 * debug_log_syslog.c - Debug output to the system log at LOG_DEBUG, as .NET does on Unix (DebugProvider.Unix.cs);
 * chosen by the build
 */

#include "iron/platform.h"
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

void iron_platform_debug_log(const char *utf8, iron_size length)
{
    char *message;

    if (!utf8 || length == (iron_size)-1) {
        return;
    }
    message = (char *)malloc(length + 1);
    if (!message) {
        return;
    }
    memcpy(message, utf8, length);
    message[length] = '\0';
    syslog(LOG_DEBUG, "%s", message);
    free(message);
}
