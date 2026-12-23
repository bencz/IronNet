/*
 * IronNet CLR Interpreter
 * marshal.c - System.Runtime.InteropServices.Marshal internal calls
 */

#include "iron/corlib.h"
#include "iron/exec.h"
#include "iron/gc.h"
#include "iron/runtime.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

static iron_result_t validate_byte_array_range(void *array, iron_i32 start_index, iron_i32 length, const char *parameter_name)
{
    iron_u32 array_length;

    if (!array) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, parameter_name);
    }
    if (start_index < 0 || length < 0) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Marshal.Copy received a negative array range");
    }
    if (iron_array_get_element_size(array) != sizeof(iron_u8)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.Copy requires a byte array");
    }

    array_length = iron_array_get_length(array);
    if ((iron_u32)start_index > array_length || (iron_u32)length > array_length - (iron_u32)start_index) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "Marshal.Copy range exceeds the byte array bounds");
    }

    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_SizeOfCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_type_t *type;
    iron_result_t layout_result;

    (void)ctx;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.SizeOf requires a Type argument and a result slot");
    }

    type = (iron_runtime_type_t *)iron_corlib_object_argument(&args[0]);
    if (!type) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "Marshal.SizeOf received a null Type");
    }

    layout_result = iron_type_compute_layout(type);
    if (!IRON_RESULT_OK(layout_result)) {
        return layout_result;
    }
    if (type->instance_size > INT32_MAX) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "The unmanaged type size exceeds System.Int32.MaxValue");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = (iron_i32)type->instance_size;
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_AllocHGlobalCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *allocation;

    (void)ctx;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.AllocHGlobal requires a byte count and a result slot");
    }

    allocation = NULL;
    if (args[0].value.i32 >= 0) {
        allocation = iron_platform_alloc_hglobal((iron_size)args[0].value.i32);
    }

    result->type = IRON_VAL_PTR;
    result->value.ptr = allocation;
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_FreeHGlobal(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    (void)result;

    if (!args || arg_count < 1) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.FreeHGlobal requires a native pointer");
    }

    iron_platform_free_hglobal(iron_corlib_pointer_argument(&args[0]));
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_CopyToNative(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *array;
    void *destination;
    iron_i32 start_index;
    iron_i32 length;
    iron_result_t validation;

    (void)ctx;
    (void)result;

    if (!args || arg_count < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.CopyToNative requires four arguments");
    }

    array = iron_corlib_object_argument(&args[0]);
    start_index = args[1].value.i32;
    destination = iron_corlib_pointer_argument(&args[2]);
    length = args[3].value.i32;
    validation = validate_byte_array_range(array, start_index, length, "Marshal.Copy received a null source array");
    if (!IRON_RESULT_OK(validation)) {
        return validation;
    }
    if (length == 0) {
        return IRON_SUCCESS;
    }
    if (!destination) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Marshal.Copy received a null native destination");
    }

    iron_memmove(destination, (const iron_u8 *)iron_array_get_const_data(array) + (iron_size)start_index, (iron_size)length);
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_CopyFromNative(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const void *source;
    void *array;
    iron_i32 start_index;
    iron_i32 length;
    iron_result_t validation;

    (void)ctx;
    (void)result;

    if (!args || arg_count < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.CopyFromNative requires four arguments");
    }

    source = iron_corlib_pointer_argument(&args[0]);
    array = iron_corlib_object_argument(&args[1]);
    start_index = args[2].value.i32;
    length = args[3].value.i32;
    validation = validate_byte_array_range(array, start_index, length, "Marshal.Copy received a null destination array");
    if (!IRON_RESULT_OK(validation)) {
        return validation;
    }
    if (length == 0) {
        return IRON_SUCCESS;
    }
    if (!source) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Marshal.Copy received a null native source");
    }

    iron_memmove((iron_u8 *)iron_array_get_data(array) + (iron_size)start_index, source, (iron_size)length);
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_PtrToStringAnsiCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const char *source;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.PtrToStringAnsi requires a native pointer and a result slot");
    }

    source = (const char *)iron_corlib_pointer_argument(&args[0]);
    if (!source) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Marshal.PtrToStringAnsi received a null pointer");
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = iron_string_new_utf8(ctx, source);
    if (!result->value.obj) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the managed ANSI string");
    }

    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_PtrToStringUniCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    const iron_u16 *source;
    iron_size length;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.PtrToStringUni requires a native pointer and a result slot");
    }

    source = (const iron_u16 *)iron_corlib_pointer_argument(&args[0]);
    if (!source) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Marshal.PtrToStringUni received a null pointer");
    }

    length = 0;
    while (source[length] != 0) {
        if (length == UINT32_MAX) {
            return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "The native UTF-16 string is too long");
        }
        length++;
    }

    result->type = IRON_VAL_OBJ;
    result->value.obj = iron_string_new_utf16(ctx, source, (iron_u32)length);
    if (!result->value.obj) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the managed UTF-16 string");
    }

    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_StringToHGlobalAnsiCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *string_object;
    char *utf8;
    iron_size byte_count;
    void *allocation;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.StringToHGlobalAnsi requires a string and a result slot");
    }

    string_object = iron_corlib_object_argument(&args[0]);
    utf8 = iron_string_to_utf8(ctx, string_object);
    allocation = NULL;
    if (utf8) {
        byte_count = strlen(utf8) + 1;
        allocation = iron_platform_alloc_hglobal(byte_count);
        if (allocation) {
            iron_memcpy(allocation, utf8, byte_count);
        }
        iron_free(ctx->allocator, utf8, byte_count);
    }

    result->type = IRON_VAL_PTR;
    result->value.ptr = allocation;
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_StringToHGlobalUniCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *string_object;
    iron_u32 length;
    iron_size byte_count;
    iron_u16 *allocation;

    (void)ctx;

    if (!args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.StringToHGlobalUni requires a string and a result slot");
    }

    string_object = iron_corlib_object_argument(&args[0]);
    length = iron_string_get_length(string_object);
    if (!iron_size_mul_add(length, sizeof(iron_u16), sizeof(iron_u16), &byte_count)) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "The managed string is too large for native UTF-16 storage");
    }

    allocation = (iron_u16 *)iron_platform_alloc_hglobal(byte_count);
    if (allocation) {
        iron_memcpy(allocation, iron_string_get_chars(string_object), (iron_size)length * sizeof(iron_u16));
        allocation[length] = 0;
    }

    result->type = IRON_VAL_PTR;
    result->value.ptr = allocation;
    return IRON_SUCCESS;
}

iron_result_t icall_Marshal_GetLastWin32Error(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    (void)ctx;
    (void)args;
    (void)arg_count;

    if (!result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.GetLastWin32Error requires a result slot");
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = iron_platform_get_last_error();
    return IRON_SUCCESS;
}

/* ============================================================================
 * System.Runtime.InteropServices.GCHandle internal calls
 *
 * A handle crosses into managed code as its iron_gc_handle_to_value (the GCHandle's IntPtr, the handle a WeakReference
 * keeps). Every value coming back is checked with iron_gc_handle_from_value, so a freed or forged value is reported to
 * the managed caller (which throws) instead of being dereferenced.
 * ============================================================================ */

/* The collector's handle type for each GCHandleType value (Weak = 0, WeakTrackResurrection = 1, Normal = 2,
 * Pinned = 3, as in the managed enum). */
static const iron_gc_handle_type_t g_gc_handle_types[] = {
    IRON_GC_HANDLE_WEAK,
    IRON_GC_HANDLE_WEAK_TRACK,
    IRON_GC_HANDLE_NORMAL,
    IRON_GC_HANDLE_PINNED,
};

#define GC_HANDLE_TYPE_COUNT ((iron_i32)(sizeof(g_gc_handle_types) / sizeof(g_gc_handle_types[0])))

static iron_gc_handle_t *gc_handle_argument(iron_exec_context_t *ctx, const iron_stack_value_t *argument)
{
    return iron_gc_handle_from_value(&ctx->gc, (uintptr_t)iron_corlib_pointer_argument(argument));
}

static void return_native_int(iron_stack_value_t *result, void *value, void *owner)
{
    result->type = IRON_VAL_PTR;
    result->value.interior.ptr = value;
    result->value.interior.owner = owner;
}

/* GCHandle.InternalAlloc(object value, GCHandleType type): a new handle's value; the caller checked the type. */
iron_result_t icall_GCHandle_InternalAlloc(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;
    iron_i32 type;

    if (!ctx || !args || arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalAlloc requires a target, a type and a result slot");
    }
    type = args[1].value.i32;
    if (type < 0 || type >= GC_HANDLE_TYPE_COUNT) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalAlloc received an invalid GCHandleType");
    }

    handle = iron_gc_handle_alloc_managed(&ctx->gc, iron_corlib_object_argument(&args[0]), g_gc_handle_types[type]);
    if (!handle) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a GC handle");
    }

    return_native_int(result, (void *)iron_gc_handle_to_value(handle), NULL);
    return IRON_SUCCESS;
}

/* GCHandle.InternalFree(IntPtr handle): false when handle is not an allocated handle. */
iron_result_t icall_GCHandle_InternalFree(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalFree requires a handle and a result slot");
    }

    handle = gc_handle_argument(ctx, &args[0]);
    if (handle) {
        iron_gc_handle_free(&ctx->gc, handle);
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = handle != NULL;
    return IRON_SUCCESS;
}

/* GCHandle.InternalGet(IntPtr handle): the target, null once a weak target was collected or when handle is not an
 * allocated handle. */
iron_result_t icall_GCHandle_InternalGet(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalGet requires a handle and a result slot");
    }

    handle = gc_handle_argument(ctx, &args[0]);
    result->type = IRON_VAL_OBJ;
    result->value.obj = handle ? iron_gc_handle_get_target(handle) : NULL;
    return IRON_SUCCESS;
}

/* GCHandle.InternalSet(IntPtr handle, object value): false when handle is not an allocated handle. */
iron_result_t icall_GCHandle_InternalSet(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;

    if (!ctx || !args || arg_count < 2 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalSet requires a handle, a target and a result slot");
    }

    handle = gc_handle_argument(ctx, &args[0]);
    if (handle) {
        iron_gc_handle_set_target(handle, iron_corlib_object_argument(&args[1]));
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = handle != NULL;
    return IRON_SUCCESS;
}

/* GCHandle.InternalGetHandleType(IntPtr handle): the GCHandleType of handle, -1 when it is not an allocated handle. */
iron_result_t icall_GCHandle_InternalGetHandleType(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;
    iron_gc_handle_type_t type;
    iron_i32 managed_type;
    iron_i32 index;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalGetHandleType requires a handle and a result slot");
    }

    managed_type = -1;
    handle = gc_handle_argument(ctx, &args[0]);
    if (handle) {
        type = iron_gc_handle_get_type(&ctx->gc, handle);
        for (index = 0; index < GC_HANDLE_TYPE_COUNT; index++) {
            if (g_gc_handle_types[index] == type) {
                managed_type = index;
                break;
            }
        }
    }

    result->type = IRON_VAL_I32;
    result->value.i32 = managed_type;
    return IRON_SUCCESS;
}

/* The address of the data of a pinned object: an array's first element, a string's first character, a boxed value's
 * value, else the first field of the class, which follows the System.Object part of the instance (CoreCLR's
 * RuntimeHelpers.GetRawData). */
static void *pinned_object_data(iron_exec_context_t *ctx, void *target)
{
    iron_runtime_type_t *type;
    iron_runtime_type_t *root;

    type = iron_managed_reference_get_type(ctx->domain, target);
    if (!type) {
        return target;
    }
    if (type->kind == IRON_KIND_ARRAY) {
        return iron_array_get_data(target);
    }
    if (type->element_type == IRON_TYPE_STRING) {
        return iron_string_get_chars(target);
    }
    if (type->kind != IRON_KIND_CLASS) {
        return target;
    }
    root = type;
    while (root->base_type) {
        root = root->base_type;
    }
    return (iron_u8 *)target + root->instance_size;
}

/* GCHandle.InternalAddrOfPinnedObject(IntPtr handle): the address of the target's data (pinned_object_data), 0 when
 * the target is null; the caller checked that handle is a pinned handle. Objects never move in this collector. */
iron_result_t icall_GCHandle_InternalAddrOfPinnedObject(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_gc_handle_t *handle;
    void *target;
    void *address;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "GCHandle.InternalAddrOfPinnedObject requires a handle and a result slot");
    }

    handle = gc_handle_argument(ctx, &args[0]);
    target = handle ? iron_gc_handle_get_target(handle) : NULL;
    address = target ? pinned_object_data(ctx, target) : NULL;

    return_native_int(result, address, address ? target : NULL);
    return IRON_SUCCESS;
}

/* Marshal.ContainsReferencesCore(object obj): whether obj's fields (an array's elements) hold references, which makes
 * it unpinnable (CoreCLR's MethodTable.ContainsGCPointers). */
iron_result_t icall_Marshal_ContainsReferencesCore(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    void *object;
    iron_runtime_type_t *type;

    if (!ctx || !args || arg_count < 1 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Marshal.ContainsReferencesCore requires an object and a result slot");
    }

    object = iron_corlib_object_argument(&args[0]);
    if (!object) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "Marshal.ContainsReferencesCore requires an object");
    }

    /* A Type object is a runtime type descriptor here; .NET's RuntimeType instance holds references (its member
     * cache), so it is never pinnable there. */
    result->type = IRON_VAL_I32;
    if (iron_domain_is_type_descriptor(ctx->domain, object)) {
        result->value.i32 = 1;
        return IRON_SUCCESS;
    }
    type = iron_managed_reference_get_type(ctx->domain, object);
    result->value.i32 = type && iron_gc_type_contains_references(type) ? 1 : 0;
    return IRON_SUCCESS;
}
