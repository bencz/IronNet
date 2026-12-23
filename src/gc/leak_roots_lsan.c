/*
 * IronNet CLR Interpreter
 * leak_roots_lsan.c - The collector's memory regions as LeakSanitizer root regions (builds with LeakSanitizer)
 */

#include "heap.h"
#include <sanitizer/lsan_interface.h>

/* LeakSanitizer scans malloc'ed blocks, globals, stacks and registered root regions, skipping what is inaccessible in
 * them (sanitizer/lsan_interface.h). */
void iron_gc_leak_roots_add(const void *memory, iron_size size)
{
    __lsan_register_root_region(memory, size);
}

void iron_gc_leak_roots_remove(const void *memory, iron_size size)
{
    __lsan_unregister_root_region(memory, size);
}
