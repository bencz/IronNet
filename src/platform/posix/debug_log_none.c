/*
 * IronNet CLR Interpreter
 * debug_log_none.c - Debug output for systems without a system log: the output is dropped; chosen by the build
 */

#include "iron/platform.h"

void iron_platform_debug_log(const char *utf8, iron_size length)
{
    (void)utf8;
    (void)length;
}
