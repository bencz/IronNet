/*
 * IronNet CLR Interpreter
 * gc.c - Simple mark-and-sweep garbage collector
 */

#include "iron/gc.h"
#include "iron/exec.h"
#include "iron/runtime.h"
#include "iron/types.h"
#include "iron/debug.h"
#include "../runtime/exec_internal.h"
#include "array_layout.h"
#include "gc_internal.h"
#include "heap.h"
#include "iron/atomic.h"
#include "iron/thread.h"
#include <limits.h>
#include <string.h>

static iron_u32 *array_lengths(iron_array_payload_t *array)
{
    return (iron_u32 *)(array + 1);
}

static const iron_u32 *array_const_lengths(const iron_array_payload_t *array)
{
    return (const iron_u32 *)(array + 1);
}

static iron_i32 *array_lower_bounds(iron_array_payload_t *array)
{
    return (iron_i32 *)(array_lengths(array) + array->rank);
}

static const iron_i32 *array_const_lower_bounds(const iron_array_payload_t *array)
{
    return (const iron_i32 *)(array_const_lengths(array) + array->rank);
}

static iron_bool gc_prepare_allocation(iron_gc_t *gc, iron_runtime_type_t *type, iron_bool *finalizable);

/* ============================================================================
 * GC Initialization
 * ============================================================================ */

iron_result_t iron_gc_init(iron_gc_t *gc, iron_exec_context_t *ctx,
                           const iron_gc_config_t *config)
{
    if (!gc || !ctx) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    memset(gc, 0, sizeof(iron_gc_t));
    gc->allocator = ctx->allocator;
    gc->exec_ctx = ctx;
    
    if (config) {
        gc->config = *config;
    } else {
        iron_gc_config_t default_config = IRON_GC_DEFAULT_CONFIG;
        gc->config = default_config;
    }
    
    IRON_DEBUG_GC("GC initialized: threshold=%lu initial=%lu max=%lu",
                 (unsigned long)gc->config.threshold,
                 (unsigned long)gc->config.initial_heap_size,
                 (unsigned long)gc->config.max_heap_size);
    
    gc->all_objects = NULL;
    gc->handles = NULL;
    gc->collection_in_progress = IRON_FALSE;
    gc->collection_generation = 0;
    gc->next_collection_heap = gc->config.threshold;
    iron_pointer_set_init(&gc->live_objects, gc->allocator);
    if (!iron_gc_heap_create(gc)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "The managed heap cannot be created");
    }
    if (gc->config.enable_finalization) {
        iron_result_t result = iron_gc_finalization_init(gc);

        if (!IRON_RESULT_OK(result)) {
            (void)iron_gc_heap_destroy(gc);
            iron_pointer_set_destroy(&gc->live_objects);
            return result;
        }
    }
    return IRON_SUCCESS;
}

void iron_gc_shutdown(iron_gc_t *gc)
{
    iron_gc_header_t *obj, *next;
    iron_u32 freed_objects;
    iron_u32 listed;
    
    if (!gc) return;
    
    listed = 0;
    IRON_DEBUG_GC("GC shutdown started with %u tracked objects", gc->stats.object_count);

    /* Free all objects: the heap's, then those allocated one by one (bounded by their count against a cyclic list) */
    freed_objects = iron_gc_heap_destroy(gc);
    for (obj = gc->all_objects; obj && listed < gc->stats.object_count; obj = next) {
        next = obj->next;
        IRON_TRACE_GC("GC shutdown object=%p next=%p size=%lu type=%s",
                      (void *)obj,
                      (void *)next,
                      (unsigned long)obj->size,
                      obj->type && obj->type->full_name ? obj->type->full_name : "<raw>");
        iron_monitor_destroy_object(gc->exec_ctx, IRON_GC_OBJECT(obj));
        iron_free(gc->allocator, obj, obj->size + sizeof(iron_gc_header_t));
        listed++;
    }
    if (obj) {
        IRON_ERROR_GC("GC allocation list is cyclic or corrupted after %u objects", listed);
    }
    freed_objects += listed;
    iron_monitor_destroy_types(gc->exec_ctx);
    
    iron_gc_handles_destroy(gc);
    iron_gc_finalization_destroy(gc);
    if (gc->mark_stack) {
        iron_free(gc->allocator, gc->mark_stack, gc->mark_stack_capacity * sizeof(*gc->mark_stack));
    }
    IRON_DEBUG_GC("GC shutdown released %u objects", freed_objects);
    iron_pointer_set_destroy(&gc->live_objects);
    memset(gc, 0, sizeof(iron_gc_t));
}

/* ============================================================================
 * Object Allocation
 * ============================================================================ */

/* Whether the heap stays within config.max_heap_size after charging bytes more. */
static iron_bool gc_heap_has_room(const iron_gc_t *gc, iron_size bytes)
{
    return bytes <= gc->config.max_heap_size && gc->stats.current_heap_size <= gc->config.max_heap_size - bytes;
}

/* What an object of total_size bytes, header included, is charged: its cell when it gets one. */
static iron_size gc_charge(iron_size total_size)
{
    return total_size <= IRON_GC_SMALL_LIMIT ? iron_gc_class_size(iron_gc_size_class(total_size)) : total_size;
}

static void *gc_alloc_object(iron_gc_t *gc, iron_runtime_type_t *type, iron_size size)
{
    iron_gc_header_t *header;
    iron_size total_size;
    iron_size charged;
    iron_bool finalizable;
    void *obj;
    
    if (!gc || !gc->allocator) return NULL;

    if (type && type->kind != IRON_KIND_ARRAY && type->kind != IRON_KIND_POINTER && type->kind != IRON_KIND_BYREF && type->kind != IRON_KIND_FNPTR) {
        iron_result_t layout_result;

        /* The layout of a loaded type is final (layout.c); one computed while a base or field type still loaded is
         * computed again until it is. */
        if (!type->layout_computed || type->load_level != IRON_LOAD_COMPLETE) {
            layout_result = iron_type_compute_layout(type);
            if (!IRON_RESULT_OK(layout_result)) {
                return NULL;
            }
        }
        if (size < type->instance_size) {
            size = type->instance_size;
        }
    }
    finalizable = IRON_FALSE;
    if (type && !gc_prepare_allocation(gc, type, &finalizable)) {
        IRON_ERROR_GC("Failed to prepare type %s for allocation", type->name ? type->name : "<unnamed>");
        gc->allocation_failed = IRON_TRUE;
        return NULL;
    }
    /* The registration's room is reserved first, so the object is never created without it. */
    finalizable = finalizable && gc->finalization;
    if (finalizable && !iron_gc_finalization_reserve(gc)) {
        gc->allocation_failed = IRON_TRUE;
        return NULL;
    }

    if (size > (iron_size)-1 - sizeof(iron_gc_header_t)) {
        return NULL;
    }

    iron_gc_collect_if_needed(gc);

    total_size = sizeof(iron_gc_header_t) + size;
    if (gc->config.max_heap_size != 0 && !gc_heap_has_room(gc, gc_charge(total_size))) {
        iron_gc_collect(gc);
        if (!gc_heap_has_room(gc, gc_charge(total_size))) {
            IRON_ERROR_GC("Managed heap limit reached while allocating %lu bytes", (unsigned long)total_size);
            gc->allocation_failed = IRON_TRUE;
            return NULL;
        }
    }

    /* A cell of the heap when the object fits one; otherwise, or when the heap cannot grow, an allocation of its own,
     * listed in all_objects and live_objects. */
    header = total_size <= IRON_GC_SMALL_LIMIT ? iron_gc_heap_alloc(gc, total_size, &charged) : NULL;
    if (header) {
        obj = (void *)(header + 1);
    } else {
        header = (iron_gc_header_t *)iron_alloc(gc->allocator, total_size);
        if (!header) {
            IRON_ERROR_GC("Failed to allocate %lu bytes", (unsigned long)total_size);
            gc->allocation_failed = IRON_TRUE;
            return NULL;
        }
        memset(header, 0, total_size);
        obj = (void *)(header + 1);
        if (!iron_pointer_set_add(&gc->live_objects, obj)) {
            iron_free(gc->allocator, header, total_size);
            gc->allocation_failed = IRON_TRUE;
            return NULL;
        }
        header->next = gc->all_objects;
        gc->all_objects = header;
        charged = total_size;
    }
    header->type = type;
    header->size = size;
    if (finalizable) {
        iron_gc_finalization_register(gc, obj);
    }
    
    /* Update stats */
    gc->stats.total_allocated += charged;
    gc->stats.current_heap_size += charged;
    gc->stats.object_count++;
    
    if (gc->stats.current_heap_size > gc->stats.peak_heap_size) {
        gc->stats.peak_heap_size = gc->stats.current_heap_size;
    }
    
    IRON_TRACE_GC("ALLOC %s size=%lu ptr=%p heap=%lu", 
                  type ? type->name : "<raw>",
                  (unsigned long)size, obj,
                  (unsigned long)gc->stats.current_heap_size);
    
    return obj;
}

void *iron_gc_alloc_object(iron_gc_t *gc, iron_runtime_type_t *type, iron_size size)
{
    return gc_alloc_object(gc, type, size);
}

void *iron_gc_alloc_copy(iron_gc_t *gc, iron_runtime_type_t *type, iron_size size, const void *source)
{
    iron_gc_copy_source_t copy;
    void *obj;

    if (!gc) {
        return NULL;
    }
    copy.previous = gc->copy_sources;
    copy.source = source;
    gc->copy_sources = &copy;
    obj = gc_alloc_object(gc, type, size);
    gc->copy_sources = copy.previous;
    if (obj && source) {
        memmove(obj, source, size);
    }
    return obj;
}


void *iron_gc_alloc_array_raw(iron_gc_t *gc, iron_runtime_type_t *element_type,
                              iron_size element_size, iron_u32 length)
{
    iron_runtime_type_t *array_type;
    iron_u32 lengths[1];

    if (!gc || !gc->exec_ctx || !gc->exec_ctx->domain || element_size == 0) {
        return NULL;
    }

    array_type = element_type ? iron_type_make_array(gc->exec_ctx->domain, element_type, 1) : NULL;
    lengths[0] = length;
    return iron_gc_alloc_mdarray_raw(gc, array_type, element_type, element_size, lengths, NULL, 1);
}

void *iron_gc_alloc_mdarray_raw(iron_gc_t *gc,
                                iron_runtime_type_t *array_type,
                                iron_runtime_type_t *element_type,
                                iron_size element_size,
                                const iron_u32 *lengths,
                                const iron_i32 *lower_bounds,
                                iron_u32 rank)
{
    iron_array_payload_t *array;
    iron_size bounds_size;
    iron_size array_size;
    iron_size element_count;
    iron_u32 dimension;

    if (!gc || !array_type || !element_type || !lengths || element_size == 0 || rank == 0 || array_type->kind != IRON_KIND_ARRAY ||
        array_type->array_rank != rank || array_type->element != element_type) {
        return NULL;
    }

    /* Rank lengths and lower bounds; for rank 1 this places the elements at IRON_VECTOR_DATA_OFFSET (array_layout.h). */
    if (!iron_size_mul_add(rank, sizeof(iron_u32) + sizeof(iron_i32), 0, &bounds_size) || bounds_size > SIZE_MAX - sizeof(iron_array_payload_t)) {
        return NULL;
    }

    element_count = 1;
    for (dimension = 0; dimension < rank; dimension++) {
        iron_i32 lower_bound;

        lower_bound = lower_bounds ? lower_bounds[dimension] : 0;
        if ((lengths[dimension] == 0 && lower_bound == INT_MIN) ||
            (lengths[dimension] > 0 && (iron_i64)lower_bound + (iron_i64)lengths[dimension] - 1 > INT_MAX)) {
            return NULL;
        }
        if (!iron_size_mul_add(element_count, lengths[dimension], 0, &element_count) || element_count > UINT32_MAX) {
            return NULL;
        }
    }

    if (!iron_size_mul_add(element_count, element_size, sizeof(iron_array_payload_t) + bounds_size, &array_size)) {
        return NULL;
    }

    IRON_TRACE_GC("ALLOC_ARRAY type=%s elem_size=%lu length=%lu rank=%u total=%lu",
                  element_type ? element_type->name : "<raw>",
                  (unsigned long)element_size, (unsigned long)element_count, rank,
                  (unsigned long)array_size);

    array = (iron_array_payload_t *)iron_gc_alloc_object(gc, array_type, array_size);
    if (!array) {
        return NULL;
    }

    array->length = (iron_u32)element_count;
    array->rank = rank;
    array->element_size = element_size;
    array->element_type = element_type;
    array->data_offset = sizeof(iron_array_payload_t) + bounds_size;

    iron_memcpy(array_lengths(array), lengths, (iron_size)rank * sizeof(iron_u32));
    if (lower_bounds) {
        iron_memcpy(array_lower_bounds(array), lower_bounds, (iron_size)rank * sizeof(iron_i32));
    }

    return array;
}

iron_u32 iron_array_get_length(const void *array)
{
    const iron_array_payload_t *payload;

    if (!array) {
        return 0;
    }

    payload = (const iron_array_payload_t *)array;
    return payload->length;
}

iron_u32 iron_array_get_rank(const void *array)
{
    const iron_array_payload_t *payload;

    if (!array) {
        return 0;
    }

    payload = (const iron_array_payload_t *)array;
    return payload->rank;
}

iron_bool iron_array_get_dimension_length(const void *array, iron_u32 dimension, iron_u32 *length)
{
    const iron_array_payload_t *payload;

    if (!array || !length) {
        return IRON_FALSE;
    }

    payload = (const iron_array_payload_t *)array;
    if (dimension >= payload->rank) {
        return IRON_FALSE;
    }

    *length = array_const_lengths(payload)[dimension];
    return IRON_TRUE;
}

iron_bool iron_array_get_lower_bound(const void *array, iron_u32 dimension, iron_i32 *lower_bound)
{
    const iron_array_payload_t *payload;

    if (!array || !lower_bound) {
        return IRON_FALSE;
    }

    payload = (const iron_array_payload_t *)array;
    if (dimension >= payload->rank) {
        return IRON_FALSE;
    }

    *lower_bound = array_const_lower_bounds(payload)[dimension];
    return IRON_TRUE;
}

iron_bool iron_array_get_element_offset(const void *array, const iron_i32 *indices, iron_u32 rank, iron_size *offset)
{
    const iron_array_payload_t *payload;
    const iron_u32 *lengths;
    const iron_i32 *lower_bounds;
    iron_size flattened_index;
    iron_u32 dimension;

    if (!array || !indices || !offset) {
        return IRON_FALSE;
    }

    payload = (const iron_array_payload_t *)array;
    if (rank != payload->rank) {
        return IRON_FALSE;
    }

    lengths = array_const_lengths(payload);
    lower_bounds = array_const_lower_bounds(payload);
    flattened_index = 0;
    for (dimension = 0; dimension < rank; dimension++) {
        iron_i64 relative_index;

        relative_index = (iron_i64)indices[dimension] - (iron_i64)lower_bounds[dimension];
        if (relative_index < 0 || (iron_u64)relative_index >= (iron_u64)lengths[dimension]) {
            return IRON_FALSE;
        }

        flattened_index = flattened_index * lengths[dimension] + (iron_size)relative_index;
    }

    return iron_size_mul_add(flattened_index, payload->element_size, 0, offset);
}

iron_size iron_array_get_element_size(const void *array)
{
    const iron_array_payload_t *payload;

    if (!array) {
        return 0;
    }

    payload = (const iron_array_payload_t *)array;
    return payload->element_size;
}

iron_runtime_type_t *iron_array_get_element_type(const void *array)
{
    const iron_array_payload_t *payload;

    if (!array) {
        return NULL;
    }

    payload = (const iron_array_payload_t *)array;
    return payload->element_type;
}

void *iron_array_get_data(void *array)
{
    iron_array_payload_t *payload;

    if (!array) {
        return NULL;
    }

    payload = (iron_array_payload_t *)array;
    return (iron_u8 *)payload + payload->data_offset;
}

const void *iron_array_get_const_data(const void *array)
{
    const iron_array_payload_t *payload;

    if (!array) {
        return NULL;
    }

    payload = (const iron_array_payload_t *)array;
    return (const iron_u8 *)payload + payload->data_offset;
}

/* ============================================================================
 * Mark Phase
 * ============================================================================ */

/* The header of object when it is a live managed object; NULL for anything else (type descriptors, native memory). */
static iron_gc_header_t *gc_find_object_header(const iron_gc_t *gc, const void *object)
{
    iron_gc_header_t *header;

    if (!gc || !object) {
        return NULL;
    }
    header = iron_gc_heap_object_start(gc, object);
    if (header || !iron_pointer_set_contains(&gc->live_objects, object)) {
        return header;
    }
    return IRON_GC_HEADER(object);
}

iron_bool iron_gc_is_heap_object(const iron_gc_t *gc, const void *object)
{
    return gc_find_object_header(gc, object) != NULL;
}

/* Whether address lies in the size bytes of the object at start or just past them: a managed pointer may hold the
 * address one past the last element of an array (ECMA-335 II.14.4.2, III.1.1.5.2). The next object's data starts after
 * its header, so that address belongs to no other object. */
static iron_bool gc_address_in_object(uintptr_t start, iron_size size, uintptr_t address)
{
    return address >= start && address - start <= size;
}

void *iron_gc_object_containing(const iron_gc_t *gc, void *owner, const void *address)
{
    iron_gc_header_t *header = gc_find_object_header(gc, owner);

    if (!header || !address || !gc_address_in_object((uintptr_t)owner, header->size, (uintptr_t)address)) {
        return NULL;
    }
    return owner;
}

void *iron_gc_find_containing_object(const iron_gc_t *gc, const void *address)
{
    iron_gc_header_t *header;
    uintptr_t candidate;
    iron_bool in_heap;
    void *object;

    if (!gc || !address) {
        return NULL;
    }
    object = iron_gc_heap_object_at(gc, address, &in_heap);
    if (object || in_heap) {
        return object;
    }

    candidate = (uintptr_t)address;
    for (header = gc->all_objects; header; header = header->next) {
        if (gc_address_in_object((uintptr_t)IRON_GC_OBJECT(header), header->size, candidate)) {
            return IRON_GC_OBJECT(header);
        }
    }

    return NULL;
}

static void gc_mark_stack_value(iron_gc_t *gc, const iron_stack_value_t *value)
{
    void *object;

    if (!gc || !value) {
        return;
    }

    object = NULL;
    switch (value->type) {
        case IRON_VAL_OBJ:
        case IRON_VAL_VALUETYPE:
            object = value->value.obj;
            break;
        case IRON_VAL_PTR:
            /* The recorded owner avoids walking every object; an address without one may still be managed. */
            object = iron_gc_object_containing(gc, value->value.interior.owner, value->value.interior.ptr);
            if (!object) {
                object = iron_gc_find_containing_object(gc, value->value.ptr);
            }
            break;
        case IRON_VAL_BYREF:
            object = iron_gc_find_containing_object(gc, value->value.byref.ptr);
            break;
        case IRON_VAL_TYPEDREF:
            object = iron_gc_find_containing_object(gc, value->value.typedref.ptr);
            break;
        default:
            break;
    }

    if (object) {
        iron_gc_mark(gc, object);
    }
}

/* What the collector needs of a type (docs/design/gc.md, section 3.3), built once its layout is final, outside any
 * collection (iron_gc_type_prepare, called at allocation and when static storage is laid out): the byte offsets of
 * every reference slot of an instance (or of one value of a value type), those of value-type fields flattened in, and
 * the type's finalizer. An array's descriptor holds no offsets: its flags say how to scan the elements, and a
 * value-type element is scanned with the element type's descriptor. The marker never builds one: a type without a
 * descriptor (its layout was provisional) is scanned through its field metadata instead. */
#define GC_DESCRIPTOR_ARRAY_OF_REFERENCES 0x01u
#define GC_DESCRIPTOR_ARRAY_OF_VALUES     0x02u
#define GC_DESCRIPTOR_FINALIZER_KNOWN     0x04u   /* finalizer has been looked up */

struct iron_gc_descriptor {
    iron_u32 flags;
    iron_u32 reference_count;
    iron_runtime_method_t *finalizer;   /* the override of Object.Finalize, NULL when the type has none */
    iron_u32 offsets[];
};

/* Elements of an array scanned before the rest of it goes back on the mark stack, so one large array cannot make the
 * stack grow by its length. */
#define GC_ARRAY_SCAN_CHUNK 1024u

static iron_bool gc_type_is_value(const iron_runtime_type_t *type)
{
    return type && (type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM);
}

/* Whether field, an instance field, holds an object reference itself. */
static iron_bool gc_field_is_reference(const iron_runtime_field_t *field)
{
    return field->field_type ? iron_type_is_managed_reference(field->field_type) : iron_element_type_is_reference(field->element_type);
}

static iron_size gc_descriptor_size(iron_u32 reference_count)
{
    return sizeof(struct iron_gc_descriptor) + (iron_size)reference_count * sizeof(iron_u32);
}

/* Whether the layout of type is final, so a descriptor of it stays true. */
static iron_bool gc_layout_is_final(const iron_runtime_type_t *type)
{
    return type->kind == IRON_KIND_ARRAY || (type->layout_computed && type->load_level == IRON_LOAD_COMPLETE);
}

/* Visits the reference slots of an instance of type, or of a value of it, from the descriptors of its value-type
 * fields (prepared first): writes their offsets from base into offsets when it is not NULL, and returns how many
 * there are. */
static iron_u32 gc_collect_offsets(const iron_runtime_type_t *type, iron_u32 base, iron_u32 *offsets)
{
    const iron_runtime_type_t *current;
    iron_u32 count = 0;
    iron_u32 index;

    for (current = type; current; current = current->base_type) {
        for (index = 0; index < current->field_count; index++) {
            const iron_runtime_field_t *field = current->fields[index];

            if (!field || (field->attrs & IRON_FIELD_STATIC) != 0) {
                continue;
            }
            if (gc_field_is_reference(field)) {
                if (offsets) {
                    offsets[count] = base + field->offset;
                }
                count++;
            } else if (gc_type_is_value(field->field_type) && field->field_type != type && field->field_type->gc_descriptor) {
                const struct iron_gc_descriptor *nested = field->field_type->gc_descriptor;
                iron_u32 nested_index;

                for (nested_index = 0; nested_index < nested->reference_count; nested_index++) {
                    if (offsets) {
                        offsets[count] = base + field->offset + nested->offsets[nested_index];
                    }
                    count++;
                }
            }
        }
    }
    return count;
}

/* Depth of value-type fields within value-type fields iron_gc_type_prepare follows; the loader rejects value types
 * that contain each other (type-system.md), so only invalid metadata reaches it. */
#define GC_PREPARE_MAX_DEPTH 64u

static iron_result_t gc_type_prepare_at_depth(iron_allocator_t *allocator, iron_runtime_type_t *type, iron_u32 depth)
{
    struct iron_gc_descriptor *descriptor;
    iron_runtime_type_t *current;
    iron_u32 flags = 0;
    iron_u32 count = 0;
    iron_u32 index;
    iron_result_t result;

    if (!type || type->gc_descriptor || !gc_layout_is_final(type)) {
        return IRON_SUCCESS;
    }
    if (depth >= GC_PREPARE_MAX_DEPTH) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Value types nest too deeply for the collector");
    }

    if (type->kind == IRON_KIND_ARRAY) {
        if (type->element && iron_type_is_managed_reference(type->element)) {
            flags = GC_DESCRIPTOR_ARRAY_OF_REFERENCES;
        } else if (gc_type_is_value(type->element)) {
            result = gc_type_prepare_at_depth(allocator, type->element, depth + 1);
            if (!IRON_RESULT_OK(result)) {
                return result;
            }
            /* An element without a descriptor (provisional layout) leaves the array without one: scanned by fields. */
            if (!type->element->gc_descriptor) {
                return IRON_SUCCESS;
            }
            flags = type->element->gc_descriptor->reference_count != 0 ? GC_DESCRIPTOR_ARRAY_OF_VALUES : 0;
        }
        /* Arrays have no finalizer (System.Array does not override Object.Finalize). */
        flags |= GC_DESCRIPTOR_FINALIZER_KNOWN;
    } else {
        for (current = type; current; current = current->base_type) {
            for (index = 0; index < current->field_count; index++) {
                iron_runtime_field_t *field = current->fields[index];

                if (!field || (field->attrs & IRON_FIELD_STATIC) != 0 || !gc_type_is_value(field->field_type) || field->field_type == type) {
                    continue;
                }
                result = gc_type_prepare_at_depth(allocator, field->field_type, depth + 1);
                if (!IRON_RESULT_OK(result)) {
                    return result;
                }
                if (!field->field_type->gc_descriptor) {
                    return IRON_SUCCESS;
                }
            }
        }
        count = gc_collect_offsets(type, 0, NULL);
    }

    descriptor = (struct iron_gc_descriptor *)iron_alloc(allocator, gc_descriptor_size(count));
    if (!descriptor) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the collector's descriptor of a type");
    }
    descriptor->flags = flags;
    descriptor->reference_count = count;
    descriptor->finalizer = NULL;
    if (count != 0) {
        (void)gc_collect_offsets(type, 0, descriptor->offsets);
    }
    type->gc_descriptor = descriptor;
    return IRON_SUCCESS;
}

iron_result_t iron_gc_type_prepare(iron_allocator_t *allocator, iron_runtime_type_t *type)
{
    return gc_type_prepare_at_depth(allocator, type, 0);
}

static iron_bool gc_type_contains_references_at_depth(const iron_runtime_type_t *type, iron_u32 depth)
{
    const iron_runtime_type_t *current;
    iron_u32 index;

    if (!type || depth >= GC_PREPARE_MAX_DEPTH) {
        return IRON_FALSE;
    }
    if (type->gc_descriptor) {
        return type->gc_descriptor->reference_count != 0 ||
               (type->gc_descriptor->flags & (GC_DESCRIPTOR_ARRAY_OF_REFERENCES | GC_DESCRIPTOR_ARRAY_OF_VALUES)) != 0;
    }
    if (type->kind == IRON_KIND_ARRAY) {
        return type->element && (iron_type_is_managed_reference(type->element) ||
                                 (gc_type_is_value(type->element) && gc_type_contains_references_at_depth(type->element, depth + 1)));
    }
    for (current = type; current; current = current->base_type) {
        for (index = 0; index < current->field_count; index++) {
            const iron_runtime_field_t *field = current->fields[index];

            if (!field || (field->attrs & IRON_FIELD_STATIC) != 0) {
                continue;
            }
            if (gc_field_is_reference(field) ||
                (gc_type_is_value(field->field_type) && field->field_type != type && gc_type_contains_references_at_depth(field->field_type, depth + 1))) {
                return IRON_TRUE;
            }
        }
    }
    return IRON_FALSE;
}

iron_bool iron_gc_type_contains_references(const iron_runtime_type_t *type)
{
    return gc_type_contains_references_at_depth(type, 0);
}

/* What the collector needs of the statics of a type (docs/design/gc.md, section 6.3): the byte offsets of the reference
 * slots of its static data (shared_count of them), then of each thread's block of its [ThreadStatic] fields
 * (thread_count), those of value-type fields flattened in. A type without one (a value-type static's layout was
 * provisional) has its statics scanned through its field metadata. */
struct iron_gc_statics_descriptor {
    iron_u32 shared_count;
    iron_u32 thread_count;
    iron_u32 offsets[];
};

static iron_size gc_statics_descriptor_size(iron_u32 shared_count, iron_u32 thread_count)
{
    return sizeof(struct iron_gc_statics_descriptor) + ((iron_size)shared_count + thread_count) * sizeof(iron_u32);
}

/* Writes into offsets, when not NULL, the offsets of the reference slots of the statics of type stored per thread
 * (thread_static) or shared, from the descriptors of their value types (prepared first); returns how many there are. */
static iron_u32 gc_collect_static_offsets(const iron_runtime_type_t *type, iron_bool thread_static, iron_u32 *offsets)
{
    iron_u32 count = 0;
    iron_u32 index;

    for (index = 0; index < type->field_count; index++) {
        const iron_runtime_field_t *field = type->fields[index];

        if (!field || !iron_field_has_static_storage(field) || iron_field_is_thread_static(field) != thread_static) {
            continue;
        }
        if (gc_field_is_reference(field)) {
            if (offsets) {
                offsets[count] = field->offset;
            }
            count++;
        } else if (gc_type_is_value(field->field_type)) {
            const struct iron_gc_descriptor *nested = field->field_type->gc_descriptor;
            iron_u32 nested_index;

            for (nested_index = 0; nested_index < nested->reference_count; nested_index++) {
                if (offsets) {
                    offsets[count] = field->offset + nested->offsets[nested_index];
                }
                count++;
            }
        }
    }
    return count;
}

iron_result_t iron_gc_type_prepare_statics(iron_allocator_t *allocator, iron_runtime_type_t *type)
{
    struct iron_gc_statics_descriptor *descriptor;
    iron_u32 shared_count;
    iron_u32 thread_count;
    iron_u32 index;

    if (!type || type->gc_statics_descriptor) {
        return IRON_SUCCESS;
    }
    for (index = 0; index < type->field_count; index++) {
        iron_runtime_field_t *field = type->fields[index];
        iron_result_t result;

        if (!field || !iron_field_has_static_storage(field) || !gc_type_is_value(field->field_type)) {
            continue;
        }
        result = iron_gc_type_prepare(allocator, field->field_type);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
        if (!field->field_type->gc_descriptor) {
            return IRON_SUCCESS;
        }
    }
    shared_count = gc_collect_static_offsets(type, IRON_FALSE, NULL);
    thread_count = gc_collect_static_offsets(type, IRON_TRUE, NULL);
    descriptor = (struct iron_gc_statics_descriptor *)iron_alloc(allocator, gc_statics_descriptor_size(shared_count, thread_count));
    if (!descriptor) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the collector's descriptor of a type's statics");
    }
    descriptor->shared_count = shared_count;
    descriptor->thread_count = thread_count;
    (void)gc_collect_static_offsets(type, IRON_FALSE, descriptor->offsets);
    (void)gc_collect_static_offsets(type, IRON_TRUE, descriptor->offsets + shared_count);
    type->gc_statics_descriptor = descriptor;
    return IRON_SUCCESS;
}

iron_bool iron_gc_statics_have_references(const iron_runtime_type_t *type)
{
    return !type->gc_statics_descriptor || type->gc_statics_descriptor->shared_count != 0;
}

void iron_gc_type_release(iron_allocator_t *allocator, iron_runtime_type_t *type)
{
    if (type && type->gc_descriptor) {
        iron_free(allocator, type->gc_descriptor, gc_descriptor_size(type->gc_descriptor->reference_count));
        type->gc_descriptor = NULL;
    }
    if (type && type->gc_statics_descriptor) {
        iron_free(allocator, type->gc_statics_descriptor,
                  gc_statics_descriptor_size(type->gc_statics_descriptor->shared_count, type->gc_statics_descriptor->thread_count));
        type->gc_statics_descriptor = NULL;
    }
}

/* The vtable slot of Object.Finalize, found once the corlib's Object has loaded (II.10.3: every class's vtable starts
 * with its base's slots, so the slot is the same in every class). Looked up at allocation, never in a collection. */
static iron_bool gc_finalize_slot(iron_gc_t *gc, iron_u32 *slot)
{
    if (gc->finalize_slot_state == 0 && gc->exec_ctx && gc->exec_ctx->domain && gc->exec_ctx->domain->corlib) {
        iron_runtime_type_t *object = iron_domain_well_known_type(gc->exec_ctx->domain, IRON_WELL_KNOWN_OBJECT);
        iron_u32 index;

        if (object && IRON_RESULT_OK(iron_type_load_method_table(object))) {
            gc->finalize_slot_state = 2;
            for (index = 0; index < object->method_count; index++) {
                iron_runtime_method_t *method = object->methods[index];

                if (method && method->has_slot && (method->attrs & IRON_METHOD_VIRTUAL) != 0 && method->name &&
                    strcmp(method->name, "Finalize") == 0) {
                    gc->finalize_slot = method->slot;
                    gc->finalize_slot_state = 1;
                    break;
                }
            }
        }
    }
    *slot = gc->finalize_slot;
    return gc->finalize_slot_state == 1;
}

/* The finalizer in the Object.Finalize slot of a built method table: NULL when the slot holds Object's own Finalize,
 * which does nothing. Inherited finalizers count. Reads only, so a collection may call it. */
static iron_runtime_method_t *gc_vtable_finalizer(const iron_gc_t *gc, const iron_runtime_type_t *type)
{
    iron_runtime_method_t *implementation;

    if (gc->finalize_slot_state != 1 || !iron_type_method_table_built(type) || gc->finalize_slot >= type->vtable_count) {
        return NULL;
    }
    implementation = type->vtable[gc->finalize_slot].implementation;
    return implementation && !iron_type_is_well_known(implementation->declaring_type, IRON_WELL_KNOWN_OBJECT) ? implementation : NULL;
}

/* Readies type for its first instance: its descriptor, and its method table so the finalizer is known before a
 * collection needs it; *finalizable tells whether instances have a finalizer. IRON_FALSE when the descriptor cannot
 * be allocated. */
static iron_bool gc_prepare_allocation(iron_gc_t *gc, iron_runtime_type_t *type, iron_bool *finalizable)
{
    struct iron_gc_descriptor *descriptor;
    iron_u32 slot;

    if (type->gc_descriptor && (type->gc_descriptor->flags & GC_DESCRIPTOR_FINALIZER_KNOWN) != 0) {
        *finalizable = type->gc_descriptor->finalizer != NULL;
        return IRON_TRUE;
    }
    *finalizable = IRON_FALSE;
    if (!IRON_RESULT_OK(iron_gc_type_prepare(gc->exec_ctx && gc->exec_ctx->domain ? gc->exec_ctx->domain->allocator : gc->allocator, type))) {
        return IRON_FALSE;
    }
    descriptor = type->gc_descriptor;
    if (gc_type_is_value(type)) {
        /* A boxed value has no finalizer. */
        if (descriptor) {
            descriptor->flags |= GC_DESCRIPTOR_FINALIZER_KNOWN;
        }
        return IRON_TRUE;
    }
    if (type->kind == IRON_KIND_ARRAY || !gc_finalize_slot(gc, &slot)) {
        return IRON_TRUE;
    }
    (void)iron_type_load_method_table(type);
    if (descriptor) {
        descriptor->finalizer = gc_vtable_finalizer(gc, type);
        descriptor->flags |= GC_DESCRIPTOR_FINALIZER_KNOWN;
        *finalizable = descriptor->finalizer != NULL;
    } else {
        *finalizable = gc_vtable_finalizer(gc, type) != NULL;
    }
    return IRON_TRUE;
}

iron_runtime_method_t *iron_gc_type_finalizer(const iron_gc_t *gc, const iron_runtime_type_t *type)
{
    if (type->gc_descriptor && (type->gc_descriptor->flags & GC_DESCRIPTOR_FINALIZER_KNOWN) != 0) {
        return type->gc_descriptor->finalizer;
    }
    return gc_type_is_value(type) || type->kind == IRON_KIND_ARRAY ? NULL : gc_vtable_finalizer(gc, type);
}

/* Pushes object, from element next_element on for an array, on the mark stack. When the stack cannot grow, the
 * object stays marked but unscanned and gc_drain rescans the heap for such objects. */
static void gc_push(iron_gc_t *gc, void *object, iron_u32 next_element)
{
    if (gc->mark_stack_count == gc->mark_stack_capacity) {
        iron_size capacity = gc->mark_stack_capacity != 0 ? gc->mark_stack_capacity * 2 : 256;
        iron_size bytes;
        iron_gc_mark_entry_t *grown;

        if (capacity <= gc->mark_stack_capacity || !iron_size_mul_add(capacity, sizeof(*grown), 0, &bytes) ||
            !(grown = (iron_gc_mark_entry_t *)iron_realloc(gc->allocator, gc->mark_stack, gc->mark_stack_capacity * sizeof(*grown), bytes))) {
            gc->mark_stack_overflowed = IRON_TRUE;
            return;
        }
        gc->mark_stack = grown;
        gc->mark_stack_capacity = capacity;
    }
    gc->mark_stack[gc->mark_stack_count].object = object;
    gc->mark_stack[gc->mark_stack_count].next_element = next_element;
    gc->mark_stack_count++;
}

/* Marks obj and queues it for scanning when it can hold references. */
static void gc_mark_object(iron_gc_t *gc, void *obj)
{
    iron_gc_header_t *header;

    if (!obj) {
        return;
    }
    header = gc_find_object_header(gc, obj);
    if (!header) {
        IRON_WARN_GC("Ignored invalid managed reference %p", obj);
        return;
    }
    if (header->mark == gc->collection_generation) {
        return;
    }
    header->mark = gc->collection_generation;
    IRON_TRACE_GC("MARK obj=%p type=%s gen=%u", obj, header->type ? header->type->name : "<raw>", gc->collection_generation);
    if (header->type && (!header->type->gc_descriptor || header->type->gc_descriptor->reference_count != 0 ||
                         (header->type->gc_descriptor->flags & (GC_DESCRIPTOR_ARRAY_OF_REFERENCES | GC_DESCRIPTOR_ARRAY_OF_VALUES)) != 0)) {
        gc_push(gc, obj, 0);
    }
}

/* Marks the objects that the count reference slots at offsets in storage refer to. */
static void gc_mark_offsets(iron_gc_t *gc, const iron_u8 *storage, const iron_u32 *offsets, iron_u32 count)
{
    iron_u32 index;

    for (index = 0; index < count; index++) {
        void *reference;

        /* A packed layout (ClassLayout.PackingSize below the pointer size) may leave a reference misaligned. */
        memcpy(&reference, storage + offsets[index], sizeof(reference));
        gc_mark_object(gc, reference);
    }
}

/* Marks the objects the reference slots of descriptor reach in storage. */
static void gc_mark_slots(iron_gc_t *gc, const iron_u8 *storage, const struct iron_gc_descriptor *descriptor)
{
    gc_mark_offsets(gc, storage, descriptor->offsets, descriptor->reference_count);
}

/* Marks what a value of type (or an instance of it) at storage refers to through its field metadata: the path for a
 * type that has no descriptor. It recurses only into value-type fields, a depth the type's layout bounds. */
static void gc_mark_fields(iron_gc_t *gc, const iron_u8 *storage, const iron_runtime_type_t *type, iron_u32 depth)
{
    const iron_runtime_type_t *current;
    iron_u32 index;

    if (depth >= GC_PREPARE_MAX_DEPTH) {
        return;
    }
    for (current = type; current; current = current->base_type) {
        for (index = 0; index < current->field_count; index++) {
            const iron_runtime_field_t *field = current->fields[index];

            if (!field || (field->attrs & IRON_FIELD_STATIC) != 0) {
                continue;
            }
            if (gc_field_is_reference(field)) {
                void *reference;

                memcpy(&reference, storage + field->offset, sizeof(reference));
                gc_mark_object(gc, reference);
            } else if (gc_type_is_value(field->field_type) && field->field_type != type) {
                if (field->field_type->gc_descriptor) {
                    gc_mark_slots(gc, storage + field->offset, field->field_type->gc_descriptor);
                } else {
                    gc_mark_fields(gc, storage + field->offset, field->field_type, depth + 1);
                }
            }
        }
    }
}

/* Marks the objects a value of the value type type, stored at storage, refers to. */
static void gc_mark_value(iron_gc_t *gc, const void *storage, const iron_runtime_type_t *type)
{
    if (type->gc_descriptor) {
        gc_mark_slots(gc, (const iron_u8 *)storage, type->gc_descriptor);
    } else {
        gc_mark_fields(gc, (const iron_u8 *)storage, type, 0);
    }
}

/* Scans the object of entry: an object's reference slots, or the next chunk of an array's elements. */
static void gc_scan(iron_gc_t *gc, const iron_gc_mark_entry_t *entry)
{
    const iron_runtime_type_t *type = IRON_GC_HEADER(entry->object)->type;
    const iron_runtime_type_t *element_type = type->kind == IRON_KIND_ARRAY ? type->element : NULL;

    if (type->kind == IRON_KIND_ARRAY) {
        iron_u32 length;
        const iron_u8 *elements;
        iron_size element_size;
        iron_u32 end;
        iron_u32 index;
        iron_bool references = element_type && iron_type_is_managed_reference(element_type);

        if (!references && !gc_type_is_value(element_type)) {
            return;
        }
        length = iron_array_get_length(entry->object);
        elements = (const iron_u8 *)iron_array_get_const_data(entry->object);
        element_size = iron_array_get_element_size(entry->object);
        end = length - entry->next_element > GC_ARRAY_SCAN_CHUNK ? entry->next_element + GC_ARRAY_SCAN_CHUNK : length;
        if (end < length) {
            gc_push(gc, entry->object, end);
        }
        for (index = entry->next_element; index < end; index++) {
            const iron_u8 *storage = elements + (iron_size)index * element_size;

            if (references) {
                void *reference;

                memcpy(&reference, storage, sizeof(reference));
                gc_mark_object(gc, reference);
            } else {
                gc_mark_value(gc, storage, element_type);
            }
        }
        return;
    }
    gc_mark_value(gc, entry->object, type);
}

/* Scans a marked object again after the mark stack overflowed, and what that pushes. */
static void gc_rescan(iron_gc_t *gc, iron_gc_header_t *header)
{
    iron_gc_mark_entry_t entry;

    if (header->mark != gc->collection_generation || !header->type) {
        return;
    }
    entry.object = IRON_GC_OBJECT(header);
    entry.next_element = 0;
    gc_scan(gc, &entry);
    while (gc->mark_stack_count != 0) {
        entry = gc->mark_stack[--gc->mark_stack_count];
        gc_scan(gc, &entry);
    }
}

/* Scans until the mark stack is empty. Objects marked while the stack could not grow are found again by a walk of the
 * heap that rescans every marked object; rescanning a scanned object only finds its children marked. */
static void gc_drain(iron_gc_t *gc)
{
    for (;;) {
        iron_gc_header_t *header;

        while (gc->mark_stack_count != 0) {
            iron_gc_mark_entry_t entry = gc->mark_stack[--gc->mark_stack_count];

            gc_scan(gc, &entry);
        }
        if (!gc->mark_stack_overflowed) {
            return;
        }
        gc->mark_stack_overflowed = IRON_FALSE;
        iron_gc_heap_for_each(gc, gc_rescan);
        for (header = gc->all_objects; header; header = header->next) {
            gc_rescan(gc, header);
        }
    }
}

void iron_gc_mark(iron_gc_t *gc, void *obj)
{
    if (!gc || !obj) {
        return;
    }
    gc_mark_object(gc, obj);
    gc_drain(gc);
}

static void gc_sweep(iron_gc_t *gc)
{
    iron_gc_header_t **prev = &gc->all_objects;
    iron_gc_header_t *obj = gc->all_objects;
    iron_size freed_size;

    while (obj) {
        if (obj->mark != gc->collection_generation) {
            iron_gc_header_t *dead = obj;
            void *dead_obj = (void *)(dead + 1);
            *prev = obj->next;
            obj = obj->next;
            freed_size = dead->size + sizeof(iron_gc_header_t);
            gc->stats.total_freed += freed_size;
            gc->stats.current_heap_size -= freed_size;
            gc->stats.object_count--;
            iron_monitor_destroy_object(gc->exec_ctx, dead_obj);
            iron_pointer_set_remove(&gc->live_objects, dead_obj);
            iron_free(gc->allocator, dead, freed_size);
        } else {
            prev = &obj->next;
            obj = obj->next;
        }
    }
    iron_gc_heap_sweep(gc);
}

/* ============================================================================
 * Collection
 * ============================================================================ */

/* Marks the references held by the static fields of type stored in storage: the type's static data (thread_static
 * IRON_FALSE) or one thread's block of its [ThreadStatic] fields (IRON_TRUE). */
static void gc_mark_static_fields(iron_gc_t *gc, iron_runtime_type_t *type, iron_u8 *storage, iron_bool thread_static)
{
    const struct iron_gc_statics_descriptor *descriptor = type->gc_statics_descriptor;
    iron_u32 f;

    if (descriptor) {
        if (thread_static) {
            gc_mark_offsets(gc, storage, descriptor->offsets + descriptor->shared_count, descriptor->thread_count);
        } else {
            gc_mark_offsets(gc, storage, descriptor->offsets, descriptor->shared_count);
        }
        gc_drain(gc);
        return;
    }

    for (f = 0; f < type->field_count; f++) {
        iron_runtime_field_t *field = type->fields[f];
        iron_u8 *field_storage;

        if (!field || !iron_field_has_static_storage(field) || iron_field_is_thread_static(field) != thread_static) {
            continue;
        }

        field_storage = storage + field->offset;
        if (gc_field_is_reference(field)) {
            void *reference;

            /* A packed type (ClassLayout.PackingSize < pointer size) may leave the reference misaligned. */
            memcpy(&reference, field_storage, sizeof(reference));
            iron_gc_mark(gc, reference);
        } else if (gc_type_is_value(field->field_type)) {
            gc_mark_value(gc, field_storage, field->field_type);
            gc_drain(gc);
        }
    }
}

static void gc_mark_type_statics(iron_gc_t *gc, iron_runtime_type_t *type)
{
    if (type && type->static_data) {
        gc_mark_static_fields(gc, type, (iron_u8 *)type->static_data, IRON_FALSE);
    }
}

/* Marks the references in thread's blocks of thread statics (statics.c). */
static void gc_mark_thread_statics(iron_gc_t *gc, iron_thread_context_t *thread)
{
    const iron_thread_statics_t *statics = thread->thread_statics;
    iron_domain_t *domain = gc->exec_ctx->domain;
    iron_u32 slot;

    if (!statics || !domain) {
        return;
    }
    for (slot = 0; slot < statics->count; slot++) {
        if (statics->blocks[slot]) {
            gc_mark_static_fields(gc, domain->thread_static_types[slot], (iron_u8 *)statics->blocks[slot], IRON_TRUE);
        }
    }
}

static void gc_visit_reference(void *gc, void **slot)
{
    iron_gc_mark((iron_gc_t *)gc, *slot);
}

static void gc_visit_interior(void *gc, void *address)
{
    iron_gc_mark((iron_gc_t *)gc, iron_gc_find_containing_object((iron_gc_t *)gc, address));
}

static void gc_visit_value(void *gc, void *storage, iron_runtime_type_t *type)
{
    if (storage && type) {
        gc_mark_value((iron_gc_t *)gc, storage, type);
        gc_drain((iron_gc_t *)gc);
    }
}

/* The visitor every root enumerator reports to: the IR frames and the embedder's root scanner. */
static iron_gc_root_visitor_t gc_root_visitor(iron_gc_t *gc)
{
    iron_gc_root_visitor_t visitor;

    visitor.reference = gc_visit_reference;
    visitor.interior = gc_visit_interior;
    visitor.value = gc_visit_value;
    visitor.context = gc;
    return visitor;
}

/* Whether thread has ended. A stopped thread's context holds no roots (managed_thread_entry released them) and its
 * Thread object is reachable only through references to that object (iron_exec_find_managed_thread compares them), so
 * the context does not keep it alive: gc_forget_dead_threads clears it once it dies (review/gc-memory.md H5). */
static iron_bool gc_thread_stopped(iron_thread_context_t *thread)
{
    return iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) == IRON_THREAD_STOPPED;
}

static void gc_mark_thread_roots(iron_gc_t *gc, iron_thread_context_t *thread)
{
    iron_stack_frame_t *frame;
    iron_u32 index;

    if (!gc || !thread) {
        return;
    }

    if (!gc_thread_stopped(thread)) {
        iron_gc_mark(gc, thread->managed_thread);
    }
    iron_gc_mark(gc, thread->start_delegate);
    iron_gc_mark(gc, thread->start_parameter);
    iron_gc_mark(gc, thread->exception_state.current_exception);
    gc_mark_thread_statics(gc, thread);

    IRON_TRACE_GC("MARK_ROOTS: thread=%p eval_stack.size=%u current_frame=%p",
                  (void *)thread,
                  thread->eval_stack.size,
                  (void *)thread->current_frame);

    for (index = 0; index < thread->eval_stack.size; index++) {
        gc_mark_stack_value(gc, &thread->eval_stack.data[index]);
    }

    for (frame = thread->current_frame; frame; frame = frame->prev) {
        iron_finally_continuation_t *continuation;
        iron_active_catch_t *active_catch;

        IRON_TRACE_GC("MARK_ROOTS: frame method=%s args=%u locals=%u",
                      frame->method ? frame->method->name : "?",
                      frame->arg_count,
                      frame->local_count);

        iron_gc_mark(gc, frame->filter_exception);
        for (continuation = frame->finally_continuation; continuation; continuation = continuation->previous) {
            iron_gc_mark(gc, continuation->exception);
        }
        for (active_catch = frame->active_catch; active_catch; active_catch = active_catch->previous) {
            iron_gc_mark(gc, active_catch->exception);
        }

        for (index = 0; frame->args && index < frame->arg_count; index++) {
            gc_mark_stack_value(gc, &frame->args[index]);
        }
        for (index = 0; frame->locals && index < frame->local_count; index++) {
            gc_mark_stack_value(gc, &frame->locals[index]);
        }
    }
    {
        iron_gc_root_visitor_t visitor = gc_root_visitor(gc);

        iron_ir_enumerate_roots(thread, &visitor);
    }
}

static void gc_mark_roots(iron_gc_t *gc)
{
    iron_exec_context_t *ctx = gc->exec_ctx;
    iron_u32 i;
    
    IRON_TRACE_GC("MARK_ROOTS: thread_count=%u main_thread=%p", 
                 ctx->thread_count, (void*)ctx->main_thread);
    
    {
        iron_gc_copy_source_t *copy;

        /* One walk of the object list per pending copy and collection; an address outside the heap (statics, native
         * memory) has its own roots. */
        for (copy = gc->copy_sources; copy; copy = copy->previous) {
            iron_gc_mark(gc, iron_gc_find_containing_object(gc, copy->source));
        }
    }

    /* Mark from main thread first because it may not be present in the worker array. */
    gc_mark_thread_roots(gc, ctx->main_thread);
    
    /* Mark from other threads */
    for (i = 0; i < ctx->thread_count; i++) {
        iron_thread_context_t *thread = ctx->threads[i];
        
        if (thread && thread != ctx->main_thread) {
            gc_mark_thread_roots(gc, thread);
        }
    }
    
    iron_gc_handles_mark(gc);
    iron_gc_finalization_mark_roots(gc);
    
    if (ctx->domain) {
        for (i = 0; i < ctx->domain->assembly_count; i++) {
            if (ctx->domain->assemblies[i]) {
                iron_gc_mark(gc, ctx->domain->assemblies[i]->managed_object);
            }
        }
        /* The types whose static data may hold references register there when it is allocated (statics.c). */
        for (i = 0; i < ctx->domain->static_root_type_count; i++) {
            gc_mark_type_statics(gc, ctx->domain->static_root_types[i]);
        }
    }
    
    if (gc->scan_roots) {
        iron_gc_root_visitor_t visitor = gc_root_visitor(gc);

        gc->scan_roots(&visitor, gc->scan_roots_data);
    }
}

/* Clears the Thread object of each stopped thread the collection found dead, before the sweep frees it. A thread that
 * stopped after marking began had its Thread object marked, so the test of the mark decides. thread_lock guards
 * managed_thread for iron_exec_find_managed_thread, which runs without the execution lock. */
static void gc_forget_dead_threads(iron_gc_t *gc)
{
    iron_exec_context_t *ctx = gc->exec_ctx;
    iron_u32 index;

    if (!ctx->thread_lock) {
        return;
    }
    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    for (index = 0; index < ctx->thread_count; index++) {
        iron_thread_context_t *thread = ctx->threads[index];

        if (thread && thread->managed_thread && gc_thread_stopped(thread) && iron_gc_object_is_unmarked(gc, thread->managed_thread)) {
            thread->managed_thread = NULL;
        }
    }
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
}

iron_bool iron_gc_object_is_unmarked(const iron_gc_t *gc, const void *object)
{
    const iron_gc_header_t *header = gc_find_object_header(gc, object);

    return header && header->mark != gc->collection_generation;
}

void iron_gc_collect(iron_gc_t *gc)
{
    iron_size heap_before;
    iron_u32 objects_before;
    
    if (!gc || gc->collection_in_progress) return;
    
    heap_before = gc->stats.current_heap_size;
    objects_before = gc->stats.object_count;
    
    IRON_DEBUG_GC("=== GC COLLECTION #%u START ===", gc->stats.collection_count + 1);
    IRON_DEBUG_GC("Heap: %lu bytes, Objects: %u", 
                  (unsigned long)heap_before, objects_before);
    
    iron_gc_finalization_prepare(gc);
    gc->collection_in_progress = IRON_TRUE;
    gc->collection_generation++;
    
    /* Mark phase */
    IRON_TRACE_GC("Mark phase...");
    gc_mark_roots(gc);
    
    /* Short weak references are cleared before finalization. */
    IRON_TRACE_GC("Updating short weak references...");
    iron_gc_handles_clear_unmarked(gc, IRON_GC_HANDLE_WEAK);

    /* Registered objects found dead move to the ready queue and keep what they reach alive for their finalizers, which
     * the finalizer thread runs after the collection. */
    iron_gc_finalization_scan(gc);

    /* Resurrection-tracking handles survive until the object is truly reclaimable. */
    IRON_TRACE_GC("Updating resurrection-tracking weak references...");
    iron_gc_handles_clear_unmarked(gc, IRON_GC_HANDLE_WEAK_TRACK);
    gc_forget_dead_threads(gc);
    
    /* Sweep phase */
    IRON_TRACE_GC("Sweep phase...");
    gc_sweep(gc);
    
    gc->stats.collection_count++;
    gc->collection_in_progress = IRON_FALSE;
    iron_gc_finalization_after_collection(gc);
    /* The next collection waits until the heap has doubled past what survived (stress mode, threshold 0, keeps
     * collecting before every allocation). */
    if (gc->config.threshold == 0) {
        gc->next_collection_heap = 0;
    } else {
        gc->next_collection_heap = gc->stats.current_heap_size > SIZE_MAX / 2 ? SIZE_MAX : gc->stats.current_heap_size * 2;
        if (gc->next_collection_heap < gc->config.threshold) {
            gc->next_collection_heap = gc->config.threshold;
        }
    }
    
    IRON_DEBUG_GC("=== GC COLLECTION #%u END ===", gc->stats.collection_count);
    IRON_DEBUG_GC("Freed: %lu bytes, %u objects", 
                  (unsigned long)(heap_before - gc->stats.current_heap_size),
                  objects_before - gc->stats.object_count);
    IRON_DEBUG_GC("Heap now: %lu bytes, Objects: %u",
                  (unsigned long)gc->stats.current_heap_size, 
                  gc->stats.object_count);
}

void iron_gc_collect_if_needed(iron_gc_t *gc)
{
    if (!gc) return;
    
    if (gc->stats.current_heap_size >= gc->next_collection_heap) {
        IRON_TRACE_GC("COLLECT_NEEDED heap=%lu next=%lu",
                     (unsigned long)gc->stats.current_heap_size,
                     (unsigned long)gc->next_collection_heap);
        iron_gc_collect(gc);
    }
}

void iron_gc_get_stats(iron_gc_t *gc, iron_gc_stats_t *stats)
{
    if (!gc || !stats) return;
    *stats = gc->stats;
}

/* ============================================================================
 * Object Operations
 * ============================================================================ */

/* GC.SuppressFinalize and GC.ReRegisterForFinalize follow CoreCLR: suppression is one header flag, which the
 * collector and the finalizer thread consume (iron_gc_take_finalize_suppressed) when they meet a registration of the
 * object; re-registering a suppressed object clears the flag, re-registering any other object adds a registration
 * (examples/FinalizerRegistrationTest.cs). */
void iron_gc_suppress_finalize(void *obj)
{
    if (obj) {
        IRON_GC_HEADER(obj)->flags |= IRON_GC_NO_FINALIZE;
    }
}

iron_bool iron_gc_reregister_finalize(iron_gc_t *gc, void *obj)
{
    iron_gc_header_t *header;

    if (!gc || !obj) {
        return IRON_TRUE;
    }
    header = IRON_GC_HEADER(obj);
    if ((header->flags & IRON_GC_NO_FINALIZE) != 0) {
        header->flags &= ~(iron_u32)IRON_GC_NO_FINALIZE;
        return IRON_TRUE;
    }
    if (!gc->finalization || !header->type || !iron_gc_type_finalizer(gc, header->type)) {
        return IRON_TRUE;
    }
    if (!iron_gc_finalization_reserve(gc)) {
        return IRON_FALSE;
    }
    iron_gc_finalization_register(gc, obj);
    return IRON_TRUE;
}

iron_bool iron_gc_take_finalize_suppressed(void *object)
{
    iron_gc_header_t *header = IRON_GC_HEADER(object);

    if ((header->flags & IRON_GC_NO_FINALIZE) == 0) {
        return IRON_FALSE;
    }
    header->flags &= ~(iron_u32)IRON_GC_NO_FINALIZE;
    return IRON_TRUE;
}

/* ============================================================================
 * Write Barriers
 * ============================================================================ */

void iron_gc_write_barrier(void *obj, void **field, void *value)
{
    (void)obj;
    memcpy(field, &value, sizeof(value));
}

void iron_gc_write_barrier_value(void *obj, void *field_addr,
                                 iron_runtime_type_t *field_type,
                                 const void *value)
{
    (void)obj;
    if (field_type) {
        memcpy(field_addr, value, field_type->instance_size);
    }
}

void iron_gc_set_root_scanner(iron_gc_t *gc, iron_gc_root_scanner_fn scanner, void *user_data)
{
    if (!gc) return;
    gc->scan_roots = scanner;
    gc->scan_roots_data = user_data;
}
