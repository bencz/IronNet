/*
 * IronNet CLR Interpreter
 * corlib/value.c - Shared internal-call argument representation helpers
 */

#include "iron/corlib.h"
#include <stdint.h>
#include <string.h>

void *iron_corlib_object_argument(const iron_stack_value_t *argument)
{
    if (!argument) {
        return NULL;
    }

    switch (argument->type) {
        case IRON_VAL_PTR:
            return argument->value.ptr;

        case IRON_VAL_BYREF:
            return argument->value.byref.ptr;

        case IRON_VAL_OBJ:
        case IRON_VAL_VALUETYPE:
            return argument->value.obj;

        default:
            return NULL;
    }
}

const void *iron_corlib_value_argument_data(const iron_stack_value_t *argument)
{
    void *storage;

    if (!argument) {
        return NULL;
    }

    storage = iron_corlib_object_argument(argument);
    if (storage) {
        return storage;
    }

    switch (argument->type) {
        case IRON_VAL_I32:
        case IRON_VAL_I64:
        case IRON_VAL_F32:
        case IRON_VAL_F64:
            return &argument->value;

        default:
            return NULL;
    }
}

void *iron_corlib_pointer_argument(const iron_stack_value_t *argument)
{
    void *pointer;

    if (!argument) {
        return NULL;
    }

    switch (argument->type) {
        case IRON_VAL_PTR:
        case IRON_VAL_METHOD_PTR:
            return argument->value.ptr;

        case IRON_VAL_BYREF:
            return argument->value.byref.ptr;

        case IRON_VAL_I32:
            return (void *)(uintptr_t)(iron_u32)argument->value.i32;

        case IRON_VAL_I64:
            return (void *)(uintptr_t)(iron_u64)argument->value.i64;

        case IRON_VAL_OBJ:
        case IRON_VAL_VALUETYPE:
            if (!argument->value.obj) {
                return NULL;
            }

            pointer = NULL;
            memcpy(&pointer, argument->value.obj, sizeof(pointer));
            return pointer;

        default:
            return NULL;
    }
}
