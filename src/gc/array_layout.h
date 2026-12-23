/*
 * IronNet CLR Interpreter
 * array_layout.h - The layout of array objects, for the collector and the execution core's inline array access; not
 * part of the embedding API (iron_array_get_length and iron_array_get_data are its out-of-line forms)
 */

#ifndef IRON_GC_ARRAY_LAYOUT_H
#define IRON_GC_ARRAY_LAYOUT_H

#include "iron/gc.h"

/* The payload of every array object: this header, then rank lengths (iron_u32), rank lower bounds (iron_i32), then
 * the elements at data_offset, 8-aligned. */
typedef struct iron_array_payload {
    iron_u32 length;                  /* total number of elements */
    iron_u32 rank;
    iron_size element_size;
    iron_runtime_type_t *element_type;
    iron_size data_offset;            /* from the start of the payload */
    iron_size alignment_padding;
} iron_array_payload_t;

/* Object payloads and array elements start 8-aligned on every target, so int64 and double fields meet the alignment
 * of the 64-bit atomics (the backing allocator returns at least 8-aligned memory). */
_Static_assert(sizeof(iron_gc_header_t) % 8 == 0, "object payloads must start 8-aligned");
_Static_assert(sizeof(iron_array_payload_t) % 8 == 0, "array elements must start 8-aligned");

/* Where the elements of a vector (rank 1, zero-based) start: after the payload header, its one length and its one lower
 * bound. Every vector has this data_offset (iron_gc_alloc_mdarray_raw). */
#define IRON_VECTOR_DATA_OFFSET (sizeof(iron_array_payload_t) + sizeof(iron_u32) + sizeof(iron_i32))
_Static_assert(IRON_VECTOR_DATA_OFFSET % 8 == 0, "vector elements must start 8-aligned");

/* The element count of array (any rank). */
static inline iron_u32 iron_array_length_inline(const void *array)
{
    return ((const iron_array_payload_t *)array)->length;
}

/* The first element of vector, an array of rank 1. */
static inline void *iron_vector_data_inline(void *vector)
{
    return (iron_u8 *)vector + IRON_VECTOR_DATA_OFFSET;
}

#endif /* IRON_GC_ARRAY_LAYOUT_H */
