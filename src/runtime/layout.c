/*
 * IronNet CLR Interpreter
 * layout.c - Instance layout of types
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

iron_size iron_type_storage_size(const iron_runtime_type_t *type)
{
    if (!type) {
        return sizeof(void *);
    }

    if (iron_type_is_managed_reference(type) || type->kind == IRON_KIND_POINTER || type->kind == IRON_KIND_BYREF || type->kind == IRON_KIND_FNPTR ||
        type->element_type == IRON_TYPE_I || type->element_type == IRON_TYPE_U || type->element_type == IRON_TYPE_PTR || type->element_type == IRON_TYPE_FNPTR) {
        return sizeof(void *);
    }

    return type->instance_size;
}

static iron_result_t compute_instance_layout_guarded(iron_runtime_type_t *type);

static iron_result_t compute_instance_layout(iron_runtime_type_t *type);

/* A type whose instance layout needs its own instance layout is rejected instead of recursing without end: an
 * inheritance cycle (forbidden by II.9.1) or value types that contain each other by value, which have no finite size.
 * Static fields do not take part: a type may hold a static of a type that contains it. */
static iron_result_t compute_instance_layout_guarded(iron_runtime_type_t *type)
{
    iron_result_t result;

    if (!type) return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null type");
    if (type->layout_in_progress) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Type layout depends on itself");
    }
    type->layout_in_progress = IRON_TRUE;
    result = compute_instance_layout(type);
    type->layout_in_progress = IRON_FALSE;
    return result;
}

/* Computes the instance layout. Static storage is laid out at the first access to a static field
 * (iron_field_get_address), when the types of the static fields are complete: a type is often laid out while it is
 * still loading, before every field type it names has its final size. */
iron_result_t iron_type_compute_layout(iron_runtime_type_t *type)
{
    return compute_instance_layout_guarded(type);
}

/* Whether the layout of a type is final: computed after the type has loaded, or fixed by the corlib table for a
 * primitive. A layout that reads one that is not final (a base class, a value-type field) is computed again at the next
 * allocation (gc.c) and by every later layout that reads it. */
iron_bool iron_type_layout_is_final(const iron_runtime_type_t *type)
{
    return type->layout_computed && (type->load_level == IRON_LOAD_COMPLETE || iron_element_type_is_primitive(type->element_type));
}

static iron_result_t compute_instance_layout(iron_runtime_type_t *type)
{
    iron_bool provisional = IRON_FALSE;
    iron_u32 offset = 0;
    iron_u32 max_align = 1;
    iron_u32 effective_packing;
    iron_bool explicit_layout;
    iron_u32 i;
    
    if (!type) return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null type");

    /* An instance named while its definition loaded has no members yet; it gets them, and its layout, once the
     * definition has loaded. Until then it is laid out later, like any type still loading up the call stack. */
    if (type->is_generic_instance && type->load_level == IRON_LOAD_IDENTITY && !type->loading) {
        if (type->generic_definition->load_level != IRON_LOAD_COMPLETE && type->generic_definition->load_level != IRON_LOAD_FAILED) {
            return IRON_SUCCESS;
        }
        return iron_generic_instance_complete(type) ? IRON_SUCCESS : IRON_ERROR(IRON_ERR_INVALID_TYPE, "The generic instance cannot be loaded");
    }

    if ((type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM) &&
        type->element_type != IRON_TYPE_END && type->element_type != IRON_TYPE_VALUETYPE && type->element_type != IRON_TYPE_GENERICINST) {
        iron_size primitive_size;

        primitive_size = iron_element_type_size(type->element_type);
        if (primitive_size == 0 || primitive_size > UINT32_MAX) {
            return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Primitive type has an invalid storage size");
        }

        type->instance_size = (iron_u32)primitive_size;
        type->alignment = (iron_u32)primitive_size;
        type->layout_computed = IRON_TRUE;
        return IRON_SUCCESS;
    }
    
    explicit_layout = (type->attrs & IRON_TYPE_LAYOUT_MASK) == IRON_TYPE_EXPLICIT_LAYOUT;
    effective_packing = type->packing_size != 0 ? type->packing_size : 8;

    /* Value types do not embed the managed System.ValueType/Enum base object. */
    if (type->base_type && type->kind != IRON_KIND_VALUETYPE && type->kind != IRON_KIND_ENUM) {
        iron_result_t res;

        res = compute_instance_layout_guarded(type->base_type);
        if (!IRON_RESULT_OK(res)) return res;

        offset = type->base_type->instance_size;
        max_align = type->base_type->alignment;
        provisional = !iron_type_layout_is_final(type->base_type);
    }
    
    /* Compute field offsets */
    for (i = 0; i < type->field_count; i++) {
        iron_runtime_field_t *field = type->fields[i];
        iron_u32 field_size;
        iron_u32 field_align;
        
        if (!field || (field->attrs & IRON_FIELD_STATIC) != 0) continue;

        if (field->field_type && field->field_type != type &&
            (field->field_type->kind == IRON_KIND_VALUETYPE || field->field_type->kind == IRON_KIND_ENUM)) {
            iron_result_t field_layout_result;

            field_layout_result = compute_instance_layout_guarded(field->field_type);
            if (!IRON_RESULT_OK(field_layout_result)) {
                return field_layout_result;
            }
            provisional = provisional || !iron_type_layout_is_final(field->field_type);
        }

        field_size = field->field_type ? (iron_u32)iron_type_storage_size(field->field_type) : field->size;
        if (field->field_type && (field->field_type->kind == IRON_KIND_VALUETYPE || field->field_type->kind == IRON_KIND_ENUM)) {
            field_align = field->field_type->alignment;
        } else {
            field_align = field_size;
        }

        if (field_size == 0) field_size = sizeof(void*);
        if (field_align == 0) field_align = sizeof(void*);

        if (field_align > effective_packing) {
            field_align = effective_packing;
        }

        if (explicit_layout) {
            if (field->offset > UINT32_MAX - field_size) {
                return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Explicit field layout exceeds the supported type size");
            }
            if (offset < field->offset + field_size) {
                offset = field->offset + field_size;
            }
        } else {
            offset = (offset + field_align - 1) & ~(field_align - 1);
            field->offset = offset;
            field->size = field_size;
            offset += field_size;
        }
        
        if (field_align > max_align) {
            max_align = field_align;
        }
    }
    
    /* Final alignment */
    if (offset > UINT32_MAX - (max_align - 1)) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Type layout exceeds the supported instance size");
    }
    type->instance_size = (offset + max_align - 1) & ~(max_align - 1);
    if (type->metadata_size > type->instance_size) {
        type->instance_size = type->metadata_size;
    }
    if (type->instance_size == 0) {
        type->instance_size = (type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM) ? 1 : (iron_u32)sizeof(void *);
    }
    type->alignment = max_align;

    type->layout_computed = !provisional;
    return IRON_SUCCESS;
}
