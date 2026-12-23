/*
 * IronNet CLR Interpreter
 * leak_roots_none.c - No leak checker to tell about the collector's memory regions
 */

#include "heap.h"

void iron_gc_leak_roots_add(const void *memory, iron_size size)
{
    (void)memory;
    (void)size;
}

void iron_gc_leak_roots_remove(const void *memory, iron_size size)
{
    (void)memory;
    (void)size;
}
