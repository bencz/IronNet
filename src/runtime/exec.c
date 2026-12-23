/*
 * IronNet CLR Interpreter
 * exec.c - IL Execution engine implementation
 */

#include "iron/exec.h"
#include "iron/opcodes.h"
#include "exec_internal.h"
#include "loader.h"
#include "token_cache.h"
#include "ir/ir_internal.h"
#include "ir/ir_arith.h"
#include "iron/metadata.h"
#include "iron/runtime.h"
#include "iron/gc.h"
#include "iron/types.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include "iron/corlib.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Forward declarations for helper functions */
static iron_result_t resolve_method_token(iron_thread_context_t *thread,
                                          iron_u32 token,
                                          iron_runtime_method_t **out_method,
                                          iron_assembly_t **out_assembly);
static iron_result_t call_method(iron_thread_context_t *thread,
                                 iron_runtime_method_t *method,
                                 iron_assembly_t *assembly,
                                 iron_bool is_newobj);
static iron_u32 get_method_param_count_from_sig(const iron_u8 *sig_data, iron_u32 sig_size);
static iron_runtime_field_t *resolve_runtime_field(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_u32 field_token);
static iron_runtime_type_t *resolve_type_spec(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_token_t token);
static void frame_generic_context(const iron_thread_context_t *thread, iron_runtime_type_t ***type_arguments, iron_u32 *type_argument_count,
                                  iron_runtime_type_t ***method_arguments, iron_u32 *method_argument_count);
static iron_bool build_signature_string_with_metadata(const iron_metadata_t *meta,
                                                     const iron_u8 *sig_data,
                                                     iron_u32 sig_size,
                                                     char *out_sig,
                                                     iron_u32 out_size);
static iron_bool format_internal_call_key(char *key, iron_size key_size, const char *namespace_, const char *type_name, const char *method_name, const char *signature);

/* Bytes for the parameter-list part of an internal-call key. */
#define IRON_INTERNAL_CALL_SIGNATURE_SIZE 512
static iron_result_t invoke_array_get(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result);
static iron_result_t invoke_array_set(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result);
static iron_result_t invoke_array_address(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result);
static iron_result_t invoke_array_constructor(iron_exec_context_t *ctx, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result);
static iron_result_t convert_managed_call_error(iron_thread_context_t *thread, iron_result_t result);
static iron_interp_result_t throw_unresolved_token(iron_thread_context_t *thread, iron_token_t token);

static iron_assembly_t *get_frame_assembly(const iron_stack_frame_t *frame)
{
    if (!frame || !frame->method || !frame->method->declaring_type || !frame->method->declaring_type->module) {
        return NULL;
    }

    return frame->method->declaring_type->module->assembly;
}

/* Appends the name of type as .NET writes it to builder, or "<unknown type>", for diagnostics: constructed types have no
 * stored name. */
static void append_diagnostic_type_name(iron_string_builder_t *builder, const iron_runtime_type_t *type)
{
    if (type) {
        iron_type_append_name(builder, type, IRON_TYPE_NAME_TO_STRING);
    } else {
        iron_sb_append_cstr(builder, "<unknown type>");
    }
}

/* Logs (debug level) that a call of method failed with result. The text is built on the heap: this runs on the call
 * path, whose native frames bound the recursion depth. */
static void log_call_failure(const char *what, const iron_runtime_method_t *method, iron_result_t result)
{
    iron_string_builder_t text;

    if (!iron_debug_should_log(IRON_LOG_DEBUG, IRON_LOG_COMP_EXEC)) {
        return;
    }
    iron_sb_init(&text, NULL, 128);
    append_diagnostic_type_name(&text, method->declaring_type);
    iron_sb_append_cstr(&text, "::");
    iron_sb_append_cstr(&text, method->name ? method->name : "<unknown method>");
    IRON_DEBUG_EXEC("%s: %s: %s: %s", what, text.data ? text.data : "", iron_error_str(result.error),
                    result.message ? result.message : "no diagnostic message");
    iron_sb_destroy(&text);
}

/* Logs that an access to field (token) failed; value_type is the type of the value stored, when one is known. */
static void log_field_failure(const char *what, iron_token_t token, iron_runtime_field_t *field, const iron_runtime_type_t *value_type)
{
    iron_string_builder_t text;

    if (!iron_debug_should_log(IRON_LOG_ERROR, IRON_LOG_COMP_EXEC)) {
        return;
    }
    iron_sb_init(&text, NULL, 128);
    append_diagnostic_type_name(&text, field->declaring_type);
    iron_sb_append_cstr(&text, "::");
    iron_sb_append_cstr(&text, field->name ? field->name : "<unknown field>");
    iron_sb_append_cstr(&text, ", field_type=");
    append_diagnostic_type_name(&text, iron_field_get_type(field));
    iron_sb_append_cstr(&text, ", value_type=");
    if (value_type) {
        append_diagnostic_type_name(&text, value_type);
    } else {
        iron_sb_append_cstr(&text, "<not an object>");
    }
    IRON_ERROR_EXEC("%s: token 0x%08X (%s, offset=%u, static storage=%u)", what, token, text.data ? text.data : "", field->offset,
                    field->declaring_type ? field->declaring_type->static_data_size : 0);
    iron_sb_destroy(&text);
}

static const char *get_array_interface_bridge_name(const iron_runtime_method_t *contract)
{
    const iron_runtime_type_t *interface_definition;

    if (!contract || !contract->name || !contract->declaring_type || contract->declaring_type->generic_arg_count != 1 ||
        !contract->declaring_type->generic_args || !contract->declaring_type->generic_args[0]) {
        return NULL;
    }

    interface_definition = contract->declaring_type->generic_definition;
    if (!iron_type_is_array_generic_interface(interface_definition)) {
        return NULL;
    }

    if (iron_type_is_well_known(interface_definition, IRON_WELL_KNOWN_IENUMERABLE_T) && strcmp(contract->name, "GetEnumerator") == 0) {
        return "InternalGetEnumerator";
    }
    if (iron_type_is_well_known(interface_definition, IRON_WELL_KNOWN_ICOLLECTION_T) ||
        iron_type_is_well_known(interface_definition, IRON_WELL_KNOWN_IREADONLY_COLLECTION_T)) {
        if (strcmp(contract->name, "get_Count") == 0) {
            return "InternalGetCount";
        }
        if (strcmp(contract->name, "get_IsReadOnly") == 0) {
            return "InternalGetIsReadOnly";
        }
        if (strcmp(contract->name, "Add") == 0) {
            return "InternalAdd";
        }
        if (strcmp(contract->name, "Clear") == 0) {
            return "InternalClear";
        }
        if (strcmp(contract->name, "Contains") == 0) {
            return "InternalContains";
        }
        if (strcmp(contract->name, "CopyTo") == 0) {
            return "InternalCopyTo";
        }
        if (strcmp(contract->name, "Remove") == 0) {
            return "InternalRemove";
        }
    }

    if (iron_type_is_well_known(interface_definition, IRON_WELL_KNOWN_ILIST_T) ||
        iron_type_is_well_known(interface_definition, IRON_WELL_KNOWN_IREADONLY_LIST_T)) {
        if (strcmp(contract->name, "get_Item") == 0) {
            return "InternalGetItem";
        }
        if (strcmp(contract->name, "set_Item") == 0) {
            return "InternalSetItem";
        }
        if (strcmp(contract->name, "IndexOf") == 0) {
            return "InternalIndexOf";
        }
        if (strcmp(contract->name, "Insert") == 0) {
            return "InternalInsert";
        }
        if (strcmp(contract->name, "RemoveAt") == 0) {
            return "InternalRemoveAt";
        }
    }

    return NULL;
}

/* Whether candidate and contract have the same parameter types (their signatures are loaded here). */
static iron_bool method_parameters_match(iron_runtime_method_t *candidate, const iron_runtime_method_t *contract)
{
    iron_u32 index;

    if (candidate->param_count != contract->param_count || !IRON_RESULT_OK(iron_method_load_signature(candidate)) ||
        !IRON_RESULT_OK(iron_method_load_signature((iron_runtime_method_t *)contract))) {
        return IRON_FALSE;
    }
    for (index = 0; index < contract->param_count; index++) {
        if (candidate->params[index]->param_type != contract->params[index]->param_type) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static iron_runtime_method_t *find_array_interface_implementation(iron_runtime_type_t *array_type, const iron_runtime_method_t *contract)
{
    const char *bridge_name;
    iron_runtime_type_t *current;
    iron_runtime_type_t *generic_argument;

    if (!array_type || array_type->kind != IRON_KIND_ARRAY || array_type->element_type != IRON_TYPE_SZARRAY || array_type->array_rank != 1) {
        return NULL;
    }

    bridge_name = get_array_interface_bridge_name(contract);
    if (!bridge_name) {
        return NULL;
    }

    generic_argument = contract->declaring_type->generic_args[0];
    for (current = array_type; current; current = current->base_type) {
        iron_u32 method_index;

        for (method_index = 0; method_index < current->method_count; method_index++) {
            iron_runtime_method_t *candidate;
            iron_runtime_method_t *bound_candidate;
            iron_domain_t *domain;

            candidate = current->methods[method_index];
            if (!candidate || !candidate->name || strcmp(candidate->name, bridge_name) != 0 || !candidate->is_generic_definition ||
                candidate->generic_param_count != 1 || candidate->param_count != contract->param_count) {
                continue;
            }

            domain = candidate->declaring_type && candidate->declaring_type->module && candidate->declaring_type->module->assembly
                ? candidate->declaring_type->module->assembly->domain
                : NULL;
            bound_candidate = iron_method_make_generic(domain, candidate, &generic_argument, 1);
            if (bound_candidate && method_parameters_match(bound_candidate, contract) && bound_candidate->return_type == contract->return_type) {
                return bound_candidate;
            }
        }
    }

    return NULL;
}

/* Whether type or one of its bases is base (by identity). */
static iron_bool type_derives_from(const iron_runtime_type_t *type, const iron_runtime_type_t *base)
{
    for (; type; type = type->base_type) {
        if (type == base) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* A class method called on an object outside that class's hierarchy: System.Type descriptors reached through
 * MemberInfo (netstandard binaries), while Type does not derive from MemberInfo in the corlib, bind by name and
 * parameter types to a method of the object's type or its bases. */
static iron_runtime_method_t *bind_outside_hierarchy(iron_runtime_type_t *type, const iron_runtime_method_t *contract)
{
    iron_runtime_type_t *current;
    iron_u32 index;

    for (current = type; current; current = current->base_type) {
        for (index = 0; index < current->method_count; index++) {
            iron_runtime_method_t *candidate = current->methods[index];

            if (candidate && candidate->name && contract->name && strcmp(candidate->name, contract->name) == 0 &&
                (candidate->attrs & (IRON_METHOD_STATIC | IRON_METHOD_ABSTRACT)) == 0 &&
                candidate->generic_param_count == contract->generic_param_count && method_parameters_match(candidate, contract)) {
                return candidate;
            }
        }
    }
    return NULL;
}

/* The method a callvirt or ldvirtftn of contract runs on an object of type: the vector bridges for the generic
 * interfaces of arrays, otherwise the loader's method table and interface map (iron_type_find_implementation, II.10.3
 * and II.12.2), cached per type in dispatch_cache (token_cache.h) because the loader does not cache it. NULL when
 * nothing implements contract. Runs under the execution lock. */
static iron_runtime_method_t *find_virtual_implementation(iron_runtime_type_t *type, iron_runtime_method_t *contract)
{
    const iron_token_cache_entry_t *entry;
    iron_runtime_method_t *implementation;

    if (!type || !contract) {
        return NULL;
    }
    entry = iron_token_cache_find(type->dispatch_cache, (uintptr_t)contract, IRON_TOKEN_CACHE_DISPATCH);
    if (entry) {
        return (iron_runtime_method_t *)entry->value;
    }
    implementation = find_array_interface_implementation(type, contract);
    if (!implementation && IRON_RESULT_OK(iron_type_load_method_table(type))) {
        implementation = iron_type_find_implementation(type, contract);
    }
    if (!implementation && contract->declaring_type && contract->declaring_type->kind != IRON_KIND_INTERFACE &&
        !type_derives_from(type, contract->declaring_type)) {
        implementation = bind_outside_hierarchy(type, contract);
    }
    iron_token_cache_store(&type->dispatch_cache, (uintptr_t)contract, IRON_TOKEN_CACHE_DISPATCH, implementation, NULL);
    return implementation;
}

iron_runtime_method_t *iron_exec_resolve_virtual(iron_runtime_type_t *obj_type, iron_runtime_method_t *method)
{
    iron_runtime_method_t *implementation;

    implementation = find_virtual_implementation(obj_type, method);
    return implementation ? implementation : method;
}

static iron_bool type_is_delegate(const iron_runtime_type_t *type)
{
    const iron_runtime_type_t *current;

    for (current = type; current; current = current->base_type) {
        if (iron_type_is_well_known(current, IRON_WELL_KNOWN_DELEGATE) || iron_type_is_well_known(current, IRON_WELL_KNOWN_MULTICAST_DELEGATE)) {
            return IRON_TRUE;
        }
    }

    return IRON_FALSE;
}

/* The IRON_CALL_FLAG_* of method, worked out on its first call: the checks compare method names, the call path tests
 * bits. */
static iron_u8 method_call_flags(iron_runtime_method_t *method)
{
    iron_u8 flags;

    if (method->call_flags & IRON_CALL_FLAG_CLASSIFIED) {
        return method->call_flags;
    }
    flags = IRON_CALL_FLAG_CLASSIFIED;
    if (method->name && type_is_delegate(method->declaring_type)) {
        if (strcmp(method->name, ".ctor") == 0) {
            flags |= IRON_CALL_FLAG_DELEGATE_CTOR;
        } else if (strcmp(method->name, "Invoke") == 0) {
            flags |= IRON_CALL_FLAG_DELEGATE_INVOKE;
        }
    }
    if (method->name && strcmp(method->name, ".ctor") == 0 && iron_type_is_well_known(method->declaring_type, IRON_WELL_KNOWN_STRING)) {
        flags |= IRON_CALL_FLAG_STRING_CTOR;
    }
    method->call_flags = flags;
    return flags;
}

static iron_runtime_method_t *find_bound_method(iron_runtime_type_t *type, const iron_runtime_method_t *definition)
{
    iron_u32 method_index;

    if (!type || !definition) {
        return NULL;
    }

    for (method_index = 0; method_index < type->method_count; method_index++) {
        iron_runtime_method_t *method;

        method = type->methods[method_index];
        if (method && method->token == definition->token) {
            return method;
        }
    }

    return NULL;
}

static iron_result_t initialize_delegate(iron_runtime_type_t *delegate_type, iron_stack_value_t *args, iron_u32 arg_count)
{
    iron_size delegate_size;
    iron_runtime_field_t *target_field;
    iron_runtime_field_t *method_field;
    void *delegate_object;
    void *target;
    void *method_pointer;

    if (!delegate_type || !args || arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Delegate constructor requires this, target, and method pointer");
    }

    delegate_object = args[0].value.obj;
    target = args[1].value.obj;
    method_pointer = args[2].value.ptr;
    if (!delegate_object || !method_pointer) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Delegate constructor received an invalid method pointer");
    }

    target_field = iron_type_find_instance_field(delegate_type, "_target");
    method_field = iron_type_find_instance_field(delegate_type, "_methodPtr");
    if (!target_field || !method_field) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Delegate layout does not contain the runtime target fields");
    }

    delegate_size = iron_gc_get_size(delegate_object);
    if ((iron_size)target_field->offset > delegate_size || sizeof(target) > delegate_size - target_field->offset ||
        (iron_size)method_field->offset > delegate_size || sizeof(method_pointer) > delegate_size - method_field->offset) {
        /* Names are built on the heap: this runs on the call path, whose native frames bound the recursion depth. */
        iron_string_builder_t names;

        iron_sb_init(&names, NULL, 128);
        append_diagnostic_type_name(&names, iron_gc_get_type(delegate_object));
        iron_sb_append_cstr(&names, " constructor=");
        append_diagnostic_type_name(&names, delegate_type);
        iron_sb_append_cstr(&names, " target field of ");
        append_diagnostic_type_name(&names, target_field->declaring_type);
        iron_sb_append_cstr(&names, " method field of ");
        append_diagnostic_type_name(&names, method_field->declaring_type);
        IRON_ERROR_EXEC("Delegate layout exceeds allocated storage: runtime=%s size=%zu target+%u method+%u",
                        names.data ? names.data : "", delegate_size, target_field->offset, method_field->offset);
        {
            iron_runtime_type_t *current_type;

            for (current_type = iron_gc_get_type(delegate_object); current_type; current_type = current_type->base_type) {
                iron_sb_clear(&names);
                append_diagnostic_type_name(&names, current_type);
                IRON_ERROR_EXEC("Delegate hierarchy layout: %s size=%u alignment=%u computed=%u",
                                names.data ? names.data : "",
                                current_type->instance_size,
                                current_type->alignment,
                                current_type->layout_computed);
                {
                    iron_u32 field_index;

                    for (field_index = 0; field_index < current_type->field_count; field_index++) {
                        iron_runtime_field_t *field;

                        field = current_type->fields[field_index];
                        IRON_ERROR_EXEC("Delegate hierarchy field: %s attrs=0x%04X offset=%u size=%u",
                                        field && field->name ? field->name : "<unknown field>",
                                        field ? field->attrs : 0,
                                        field ? field->offset : 0,
                                        field ? field->size : 0);
                    }
                }
            }
        }
        iron_sb_destroy(&names);
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Delegate runtime layout exceeds its allocated object storage");
    }

    iron_gc_write_barrier(delegate_object, (void **)((iron_u8 *)delegate_object + target_field->offset), target);
    memcpy((iron_u8 *)delegate_object + method_field->offset, &method_pointer, sizeof(method_pointer));
    return IRON_SUCCESS;
}

static iron_result_t invoke_delegate(iron_exec_context_t *ctx, iron_runtime_type_t *delegate_type, iron_stack_value_t *args, iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_runtime_field_t *invocation_list_field;
    iron_runtime_field_t *target_field;
    iron_runtime_field_t *method_field;
    iron_runtime_method_t *target_method;
    iron_stack_value_t *target_args;
    iron_u32 invoke_arg_count;
    iron_u32 target_arg_count;
    void *delegate_object;
    void *target;
    void *method_pointer;
    iron_bool prepend_target;
    iron_bool acquired;
    iron_result_t execution_result;

    if (!ctx || !delegate_type || !args || arg_count == 0 || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid delegate invocation parameters");
    }

    delegate_object = args[0].value.obj;
    if (!delegate_object) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "Cannot invoke a null delegate");
    }

    /* A new thread reaches this point without the execution lock; the delegate's layout can be recomputed by another
     * thread, so it is read under the lock. The lock is released before the target runs. */
    acquired = iron_exec_enter_execution(ctx);
    invocation_list_field = iron_type_find_instance_field(delegate_type, "_invocationList");
    if (invocation_list_field) {
        void *invocation_list;

        memcpy(&invocation_list, (iron_u8 *)delegate_object + invocation_list_field->offset, sizeof(invocation_list));
        if (invocation_list) {
            void **delegates;
            iron_u32 delegate_count;
            iron_u32 delegate_index;

            delegates = (void **)iron_array_get_data(invocation_list);
            delegate_count = iron_array_get_length(invocation_list);
            iron_exec_leave_execution(ctx, acquired);
            for (delegate_index = 0; delegate_index < delegate_count; delegate_index++) {
                iron_stack_value_t *multicast_args;
                iron_u32 argument_index;

                multicast_args = (iron_stack_value_t *)iron_alloc(ctx->allocator, arg_count * sizeof(iron_stack_value_t));
                if (!multicast_args) {
                    return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate multicast delegate arguments");
                }

                multicast_args[0].type = IRON_VAL_OBJ;
                multicast_args[0].value.obj = delegates[delegate_index];
                for (argument_index = 1; argument_index < arg_count; argument_index++) {
                    multicast_args[argument_index] = args[argument_index];
                }

                execution_result = invoke_delegate(ctx, iron_gc_get_type(delegates[delegate_index]), multicast_args, arg_count, result);
                iron_free(ctx->allocator, multicast_args, arg_count * sizeof(iron_stack_value_t));
                if (!IRON_RESULT_OK(execution_result)) {
                    return execution_result;
                }
            }

            return IRON_SUCCESS;
        }
    }

    target_field = iron_type_find_instance_field(delegate_type, "_target");
    method_field = iron_type_find_instance_field(delegate_type, "_methodPtr");
    if (!target_field || !method_field) {
        iron_exec_leave_execution(ctx, acquired);
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Delegate layout does not contain the runtime target fields");
    }

    memcpy(&target, (iron_u8 *)delegate_object + target_field->offset, sizeof(target));
    memcpy(&method_pointer, (iron_u8 *)delegate_object + method_field->offset, sizeof(method_pointer));
    target_method = (iron_runtime_method_t *)method_pointer;
    iron_exec_leave_execution(ctx, acquired);
    if (!target_method) {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Delegate has no target method");
    }

    invoke_arg_count = arg_count - 1;
    /* The shape follows from the counts (II.14.6.1): a target with one parameter more than Invoke (an instance method's
     * this counted) is closed over _target, also when _target is null; otherwise the Invoke arguments are the target's
     * (open static, or open instance with the first argument as this). */
    if (!IRON_RESULT_OK(iron_method_load_signature(target_method))) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Delegate target signature does not load");
    }
    prepend_target = target_method->param_count + ((target_method->attrs & IRON_METHOD_STATIC) == 0 ? 1u : 0u) == invoke_arg_count + 1u;
    target_arg_count = invoke_arg_count + (prepend_target ? 1 : 0);
    target_args = NULL;
    if (target_arg_count != 0) {
        iron_u32 source_index;
        iron_u32 destination_index;

        target_args = (iron_stack_value_t *)iron_alloc(ctx->allocator, target_arg_count * sizeof(iron_stack_value_t));
        if (!target_args) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate delegate target arguments");
        }

        destination_index = 0;
        if (prepend_target) {
            memset(&target_args[0], 0, sizeof(target_args[0]));
            target_args[0].type = IRON_VAL_OBJ;
            target_args[0].value.obj = target;
            destination_index = 1;
        }

        for (source_index = 1; source_index < arg_count; source_index++) {
            target_args[destination_index++] = args[source_index];
        }
    }
    /* An open instance delegate over a virtual method dispatches on its first argument, as .NET does. */
    if (!prepend_target && (target_method->attrs & (IRON_METHOD_STATIC | IRON_METHOD_VIRTUAL)) == IRON_METHOD_VIRTUAL && target_args &&
        target_args[0].type == IRON_VAL_OBJ && target_args[0].value.obj) {
        acquired = iron_exec_enter_execution(ctx);
        target_method = iron_exec_resolve_virtual(iron_managed_reference_get_type(ctx->domain, target_args[0].value.obj), target_method);
        iron_exec_leave_execution(ctx, acquired);
    }

    execution_result = iron_exec_method(ctx, target_method, target_args, target_arg_count, result);
    if (target_args) {
        iron_free(ctx->allocator, target_args, target_arg_count * sizeof(iron_stack_value_t));
    }

    return execution_result;
}

iron_result_t iron_exec_invoke_delegate(iron_thread_context_t *thread,
                                        void *delegate_object,
                                        void *parameter,
                                        iron_bool has_parameter,
                                        iron_stack_value_t *result)
{
    iron_stack_value_t arguments[2];
    iron_u32 argument_count;

    if (!thread || !thread->exec_ctx || !delegate_object || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid managed delegate invocation");
    }

    memset(arguments, 0, sizeof(arguments));
    arguments[0].type = IRON_VAL_OBJ;
    arguments[0].value.obj = delegate_object;
    argument_count = 1;

    if (has_parameter) {
        arguments[1].type = IRON_VAL_OBJ;
        arguments[1].value.obj = parameter;
        argument_count++;
    }

    /* Binding the target reads and fills shared method descriptors (signatures), so it runs under the execution lock;
     * the managed code it starts hands the lock over at its polls and blocking calls as usual. */
    {
        iron_bool acquired = iron_exec_enter_execution_as(thread);
        iron_result_t status = invoke_delegate(thread->exec_ctx, iron_gc_get_type(delegate_object), arguments, argument_count, result);

        iron_exec_leave_execution_as(thread, acquired);
        return status;
    }
}

static void update_method_assembly(iron_runtime_method_t *method, iron_assembly_t **assembly)
{
    if (!method || !assembly || !method->declaring_type || !method->declaring_type->module) {
        return;
    }

    *assembly = method->declaring_type->module->assembly;
}

typedef enum iron_compare_relation {
    IRON_COMPARE_LESS,
    IRON_COMPARE_LESS_OR_EQUAL,
    IRON_COMPARE_GREATER,
    IRON_COMPARE_GREATER_OR_EQUAL
} iron_compare_relation_t;

static iron_bool stack_value_is_float(const iron_stack_value_t *value)
{
    return value->type == IRON_VAL_F32 || value->type == IRON_VAL_F64;
}

static iron_f64 stack_value_to_f64(const iron_stack_value_t *value)
{
    if (value->type == IRON_VAL_F32) {
        return (iron_f64)value->value.f32;
    }

    return value->value.f64;
}

static iron_i64 stack_value_to_i64(const iron_stack_value_t *value)
{
    if (value->type == IRON_VAL_I32) {
        return (iron_i64)value->value.i32;
    }

    /* A native int is signed: on 32-bit targets its 64-bit value is the sign extension (Table III.8, conv.i8). */
    if (value->type == IRON_VAL_PTR || value->type == IRON_VAL_METHOD_PTR || value->type == IRON_VAL_OBJ) {
        return (iron_i64)(intptr_t)value->value.ptr;
    }

    if (value->type == IRON_VAL_BYREF) {
        return (iron_i64)(intptr_t)value->value.byref.ptr;
    }

    return value->value.i64;
}

static iron_u64 stack_value_to_u64(const iron_stack_value_t *value)
{
    if (value->type == IRON_VAL_I32) {
        return (iron_u64)(iron_u32)value->value.i32;
    }

    if (value->type == IRON_VAL_PTR || value->type == IRON_VAL_METHOD_PTR || value->type == IRON_VAL_OBJ) {
        return (iron_u64)(iron_size)value->value.ptr;
    }

    if (value->type == IRON_VAL_BYREF) {
        return (iron_u64)(iron_size)value->value.byref.ptr;
    }

    return (iron_u64)value->value.i64;
}

static iron_bool stack_value_is_zero(const iron_stack_value_t *value)
{
    switch (value->type) {
        case IRON_VAL_I32:
            return value->value.i32 == 0;
        case IRON_VAL_I64:
            return value->value.i64 == 0;
        case IRON_VAL_F32:
            return value->value.f32 == 0.0f;
        case IRON_VAL_F64:
            return value->value.f64 == 0.0;
        case IRON_VAL_PTR:
        case IRON_VAL_METHOD_PTR:
        case IRON_VAL_OBJ:
            return value->value.ptr == NULL;
        case IRON_VAL_BYREF:
            return value->value.byref.ptr == NULL;
        default:
            return IRON_FALSE;
    }
}

static iron_bool stack_values_equal(const iron_stack_value_t *left, const iron_stack_value_t *right)
{
    if (stack_value_is_float(left) || stack_value_is_float(right)) {
        iron_f64 left_value;
        iron_f64 right_value;

        left_value = stack_value_to_f64(left);
        right_value = stack_value_to_f64(right);
        return left_value == right_value;
    }

    return stack_value_to_u64(left) == stack_value_to_u64(right);
}

static iron_bool stack_values_compare(const iron_stack_value_t *left,
                                      const iron_stack_value_t *right,
                                      iron_compare_relation_t relation,
                                      iron_bool unsigned_or_unordered)
{
    if (stack_value_is_float(left) || stack_value_is_float(right)) {
        iron_f64 left_value;
        iron_f64 right_value;
        iron_bool unordered;

        left_value = stack_value_to_f64(left);
        right_value = stack_value_to_f64(right);
        unordered = left_value != left_value || right_value != right_value;
        if (unordered) {
            return unsigned_or_unordered;
        }

        switch (relation) {
            case IRON_COMPARE_LESS:
                return left_value < right_value;
            case IRON_COMPARE_LESS_OR_EQUAL:
                return left_value <= right_value;
            case IRON_COMPARE_GREATER:
                return left_value > right_value;
            case IRON_COMPARE_GREATER_OR_EQUAL:
                return left_value >= right_value;
        }
    }

    if (unsigned_or_unordered) {
        iron_u64 left_value;
        iron_u64 right_value;

        left_value = stack_value_to_u64(left);
        right_value = stack_value_to_u64(right);
        switch (relation) {
            case IRON_COMPARE_LESS:
                return left_value < right_value;
            case IRON_COMPARE_LESS_OR_EQUAL:
                return left_value <= right_value;
            case IRON_COMPARE_GREATER:
                return left_value > right_value;
            case IRON_COMPARE_GREATER_OR_EQUAL:
                return left_value >= right_value;
        }
    } else {
        iron_i64 left_value;
        iron_i64 right_value;

        left_value = stack_value_to_i64(left);
        right_value = stack_value_to_i64(right);
        switch (relation) {
            case IRON_COMPARE_LESS:
                return left_value < right_value;
            case IRON_COMPARE_LESS_OR_EQUAL:
                return left_value <= right_value;
            case IRON_COMPARE_GREATER:
                return left_value > right_value;
            case IRON_COMPARE_GREATER_OR_EQUAL:
                return left_value >= right_value;
        }
    }

    return IRON_FALSE;
}

static void stack_push_integer_bits(iron_eval_stack_t *stack, iron_u64 bits, iron_u32 width)
{
    if (width <= 32) {
        iron_u32 narrowed;
        iron_i32 value;

        narrowed = (iron_u32)bits;
        memcpy(&value, &narrowed, sizeof(value));
        iron_stack_push_i32(stack, value);
    } else {
        iron_i64 value;

        memcpy(&value, &bits, sizeof(value));
        iron_stack_push_i64(stack, value);
    }
}

static iron_u32 arithmetic_shift_right_u32(iron_i32 value, iron_u32 shift)
{
    iron_u32 bits;

    bits = (iron_u32)value;
    if (shift == 0) {
        return bits;
    }

    bits >>= shift;
    if (value < 0) {
        bits |= UINT32_MAX << (32U - shift);
    }

    return bits;
}

static iron_u64 arithmetic_shift_right_u64(iron_i64 value, iron_u32 shift)
{
    iron_u64 bits;

    bits = (iron_u64)value;
    if (shift == 0) {
        return bits;
    }

    bits >>= shift;
    if (value < 0) {
        bits |= UINT64_MAX << (64U - shift);
    }

    return bits;
}

static iron_bool checked_convert_integer(iron_eval_stack_t *stack,
                                         const iron_stack_value_t *source,
                                         iron_u32 target_width,
                                         iron_bool target_unsigned,
                                         iron_bool source_unsigned)
{
    iron_u64 unsigned_max;
    iron_u64 signed_max;
    iron_i64 signed_min;
    iron_u64 converted;

    if (!stack || !source || target_width == 0 || target_width > 64) {
        return IRON_FALSE;
    }

    unsigned_max = target_width == 64 ? UINT64_MAX : (((iron_u64)1 << target_width) - 1);
    signed_max = target_width == 64 ? (iron_u64)INT64_MAX : (((iron_u64)1 << (target_width - 1)) - 1);
    signed_min = target_width == 64 ? INT64_MIN : -(iron_i64)((iron_u64)1 << (target_width - 1));

    if (stack_value_is_float(source)) {
        long double floating_value;
        long double truncated_value;
        long double upper_exclusive;

        floating_value = (long double)stack_value_to_f64(source);
        if (!isfinite((double)floating_value)) {
            return IRON_FALSE;
        }

        truncated_value = truncl(floating_value);
        if (target_unsigned) {
            upper_exclusive = ldexpl(1.0L, (int)target_width);
            if (truncated_value < 0.0L || truncated_value >= upper_exclusive) {
                return IRON_FALSE;
            }
            converted = (iron_u64)truncated_value;
        } else {
            upper_exclusive = ldexpl(1.0L, (int)(target_width - 1));
            if (truncated_value < -upper_exclusive || truncated_value >= upper_exclusive) {
                return IRON_FALSE;
            }
            converted = (iron_u64)(iron_i64)truncated_value;
        }
    } else if (source_unsigned) {
        converted = stack_value_to_u64(source);
        if (converted > (target_unsigned ? unsigned_max : signed_max)) {
            return IRON_FALSE;
        }
    } else {
        iron_i64 signed_value;

        signed_value = stack_value_to_i64(source);
        if (target_unsigned) {
            if (signed_value < 0 || (iron_u64)signed_value > unsigned_max) {
                return IRON_FALSE;
            }
        } else if (signed_value < signed_min || (signed_value >= 0 && (iron_u64)signed_value > signed_max)) {
            return IRON_FALSE;
        }
        converted = (iron_u64)signed_value;
    }

    stack_push_integer_bits(stack, converted, target_width);
    return IRON_TRUE;
}

static iron_bool checked_signed_add(iron_i64 left, iron_i64 right, iron_i64 minimum, iron_i64 maximum, iron_i64 *result)
{
    if ((right > 0 && left > maximum - right) || (right < 0 && left < minimum - right)) {
        return IRON_FALSE;
    }

    *result = left + right;
    return IRON_TRUE;
}

static iron_bool checked_signed_subtract(iron_i64 left, iron_i64 right, iron_i64 minimum, iron_i64 maximum, iron_i64 *result)
{
    if ((right < 0 && left > maximum + right) || (right > 0 && left < minimum + right)) {
        return IRON_FALSE;
    }

    *result = left - right;
    return IRON_TRUE;
}

static iron_bool checked_signed_multiply(iron_i64 left, iron_i64 right, iron_i64 minimum, iron_i64 maximum, iron_i64 *result)
{
    if ((left > 0 && ((right > 0 && left > maximum / right) || (right < 0 && right < minimum / left))) ||
        (left < 0 && ((right > 0 && left < minimum / right) || (right < 0 && left < maximum / right)))) {
        return IRON_FALSE;
    }

    *result = left * right;
    return IRON_TRUE;
}

static iron_u32 stack_integer_width(const iron_stack_value_t *left, const iron_stack_value_t *right)
{
    if ((left && left->type == IRON_VAL_I64) || (right && right->type == IRON_VAL_I64)) {
        return 64;
    }
    if ((left && (left->type == IRON_VAL_PTR || left->type == IRON_VAL_BYREF)) ||
        (right && (right->type == IRON_VAL_PTR || right->type == IRON_VAL_BYREF))) {
        return (iron_u32)(sizeof(void *) * CHAR_BIT);
    }

    return 32;
}

typedef struct iron_internal_method_cache_entry {
    iron_assembly_t *assembly;
    iron_token_t token;
    iron_runtime_type_t *declaring_type;
    iron_runtime_method_t method;
    struct iron_internal_method_cache_entry *next;
} iron_internal_method_cache_entry_t;

typedef struct iron_vararg_handle {
    iron_stack_value_t *arguments;
    iron_u32 count;
} iron_vararg_handle_t;

static iron_runtime_method_t *cache_internal_method(iron_exec_context_t *ctx,
                                                     iron_assembly_t *assembly,
                                                     iron_token_t token,
                                                     const char *name,
                                                     iron_internal_call_fn internal_call,
                                                     iron_u32 param_count,
                                                     iron_bool is_static,
                                                     iron_runtime_type_t *declaring_type)
{
    iron_internal_method_cache_entry_t *entry;

    entry = (iron_internal_method_cache_entry_t *)ctx->resolved_internal_methods;
    while (entry) {
        if (entry->assembly == assembly && entry->token == token && entry->declaring_type == declaring_type) {
            return &entry->method;
        }

        entry = entry->next;
    }

    entry = (iron_internal_method_cache_entry_t *)iron_alloc(ctx->allocator, sizeof(iron_internal_method_cache_entry_t));
    if (!entry) {
        return NULL;
    }

    memset(entry, 0, sizeof(iron_internal_method_cache_entry_t));
    entry->assembly = assembly;
    entry->token = token;
    entry->declaring_type = declaring_type;
    entry->method.name = name;
    entry->method.token = token;
    entry->method.declaring_type = declaring_type;
    entry->method.is_internal_call = IRON_TRUE;
    entry->method.internal_call = internal_call;
    entry->method.param_count = param_count;
    if (is_static) {
        entry->method.attrs = IRON_METHOD_STATIC;
    }

    entry->next = (iron_internal_method_cache_entry_t *)ctx->resolved_internal_methods;
    ctx->resolved_internal_methods = entry;
    return &entry->method;
}

static iron_runtime_method_t *cache_array_method(iron_exec_context_t *ctx,
                                                 iron_assembly_t *assembly,
                                                 iron_token_t token,
                                                 const char *name,
                                                 iron_runtime_type_t *array_type,
                                                 iron_u32 param_count)
{
    iron_internal_call_fn internal_call;
    iron_runtime_method_t *method;

    if (!ctx || !assembly || !name || !array_type || array_type->kind != IRON_KIND_ARRAY) {
        return NULL;
    }

    internal_call = NULL;
    if (strcmp(name, ".ctor") == 0 && (param_count == array_type->array_rank || param_count == array_type->array_rank * 2U)) {
        internal_call = invoke_array_constructor;
    } else if (strcmp(name, "Get") == 0 && param_count == array_type->array_rank) {
        internal_call = invoke_array_get;
    } else if (strcmp(name, "Set") == 0 && param_count == array_type->array_rank + 1U) {
        internal_call = invoke_array_set;
    } else if (strcmp(name, "Address") == 0 && param_count == array_type->array_rank) {
        internal_call = invoke_array_address;
    }

    if (!internal_call) {
        return NULL;
    }

    method = cache_internal_method(ctx, assembly, token, name, internal_call, param_count, IRON_FALSE, array_type);
    if (!method) {
        return NULL;
    }

    if (strcmp(name, ".ctor") == 0) {
        method->kind = IRON_METHOD_CONSTRUCTOR;
    }
    return method;
}

/* ============================================================================
 * Evaluation Stack Implementation
 * ============================================================================ */

void iron_stack_init(iron_eval_stack_t *stack, iron_allocator_t *alloc,
                     iron_u32 capacity)
{
    stack->data = (iron_stack_value_t *)iron_alloc(alloc, (iron_size)capacity * sizeof(iron_stack_value_t));
    stack->size = 0;
    stack->capacity = stack->data ? capacity : 0;
}

void iron_stack_destroy(iron_eval_stack_t *stack, iron_allocator_t *alloc)
{
    if (stack->data) {
        iron_free(alloc, stack->data, stack->capacity * sizeof(iron_stack_value_t));
        stack->data = NULL;
    }
    stack->size = 0;
    stack->capacity = 0;
}

void iron_fail_fast(const char *message)
{
    fflush(stdout);
    fprintf(stderr, "%s\n", message);
    fflush(stderr);
    abort();
}

void iron_exec_fail_unhandled(iron_thread_context_t *thread, iron_exception_t *exception)
{
    iron_exec_context_t *ctx;
    iron_runtime_type_t *object_type;
    iron_runtime_type_t *exception_type;
    iron_runtime_method_t *to_string;
    iron_stack_value_t argument;
    iron_stack_value_t text_value;
    char *text;
    iron_string_builder_t type_name;
    char type_name_buffer[IRON_TYPE_NAME_BUFFER_SIZE];

    ctx = thread ? thread->exec_ctx : NULL;
    /* Held until the process ends: collections on other threads read this thread's roots under the lock. */
    (void)iron_exec_enter_execution(ctx);
    exception_type = exception ? iron_gc_get_type(exception) : NULL;
    text = NULL;
    object_type = ctx ? iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_OBJECT) : NULL;
    to_string = object_type ? iron_type_find_method(object_type, "ToString") : NULL;
    if (to_string && exception_type) {
        to_string = iron_exec_resolve_virtual(exception_type, to_string);
    }

    if (to_string && exception_type) {
        /* ToString runs managed code that allocates: the exception stays rooted on the evaluation stack meanwhile. */
        iron_stack_push_obj(&thread->eval_stack, exception);
        thread->exception_state.current_exception = NULL;
        memset(&argument, 0, sizeof(argument));
        argument.type = IRON_VAL_OBJ;
        argument.value.obj = exception;
        memset(&text_value, 0, sizeof(text_value));
        if (IRON_RESULT_OK(iron_exec_method(ctx, to_string, &argument, 1, &text_value)) && text_value.type == IRON_VAL_OBJ &&
            text_value.value.obj) {
            text = iron_string_to_utf8(ctx, text_value.value.obj);
        }
    }

    iron_sb_init_buffer(&type_name, NULL, type_name_buffer, sizeof(type_name_buffer));
    if (!text && exception_type) {
        append_diagnostic_type_name(&type_name, exception_type);
    }
    fflush(stdout);
    fprintf(stderr, "Unhandled exception. %s\n", text ? text : type_name.length != 0 && type_name.data ? type_name.data : "System.Exception");
    fflush(stderr);
    abort();
}

/* Every frame of a thread shares one evaluation stack: running out of it is a stack overflow, and popping an empty
 * stack can only come from invalid IL that the interpreter does not verify yet. */
void iron_stack_push(iron_eval_stack_t *stack, iron_stack_value_t value)
{
    if (stack->size >= stack->capacity) {
        iron_fail_fast("Stack overflow.");
    }
    stack->data[stack->size++] = value;
}

iron_stack_value_t iron_stack_pop(iron_eval_stack_t *stack)
{
    if (stack->size == 0) {
        iron_fail_fast("Fatal error. Invalid program: the evaluation stack underflowed.");
    }
    return stack->data[--stack->size];
}

iron_stack_value_t *iron_stack_peek(iron_eval_stack_t *stack, iron_u32 depth)
{
    if (depth >= stack->size) {
        iron_fail_fast("Fatal error. Invalid program: the evaluation stack underflowed.");
    }
    return &stack->data[stack->size - 1 - depth];
}

void iron_stack_dup(iron_eval_stack_t *stack)
{
    if (stack->size == 0) {
        iron_fail_fast("Fatal error. Invalid program: the evaluation stack underflowed.");
    }
    iron_stack_push(stack, stack->data[stack->size - 1]);
}

void iron_stack_push_i32(iron_eval_stack_t *stack, iron_i32 value)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_I32;
    sv.value.i32 = value;
    iron_stack_push(stack, sv);
}

void iron_stack_push_i64(iron_eval_stack_t *stack, iron_i64 value)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_I64;
    sv.value.i64 = value;
    iron_stack_push(stack, sv);
}

void iron_stack_push_f32(iron_eval_stack_t *stack, iron_f32 value)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_F32;
    sv.value.f32 = value;
    iron_stack_push(stack, sv);
}

void iron_stack_push_f64(iron_eval_stack_t *stack, iron_f64 value)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_F64;
    sv.value.f64 = value;
    iron_stack_push(stack, sv);
}

void iron_stack_push_ptr(iron_eval_stack_t *stack, void *value)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_PTR;
    sv.value.ptr = value;
    iron_stack_push(stack, sv);
}

/* The width in bytes of a primitive narrower than int32 (II.23.1.16), 0 for any other element type. */
static iron_u32 small_primitive_width(iron_element_type_t element_type)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_I1: case IRON_TYPE_U1: return 1;
        case IRON_TYPE_CHAR: case IRON_TYPE_I2: case IRON_TYPE_U2: return 2;
        default: return 0;
    }
}

/* A local or argument narrower than int32 lives in the low-order bytes of its slot's int32, which are also what a
 * managed pointer to it addresses (iron_stack_push_slot_byref). Code that writes through that pointer stores only those
 * bytes, so a load takes the value from them and extends it as the declared type says (III.1.6). */
static iron_i32 small_primitive_value(iron_i32 bits, iron_element_type_t element_type)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_U1: return (iron_i32)(iron_u8)(iron_u32)bits;
        case IRON_TYPE_I1: return (iron_i32)(iron_i8)(iron_u8)(iron_u32)bits;
        case IRON_TYPE_CHAR: case IRON_TYPE_U2: return (iron_i32)(iron_u16)(iron_u32)bits;
        case IRON_TYPE_I2: return (iron_i32)(iron_i16)(iron_u16)(iron_u32)bits;
        default: return bits;
    }
}

/* Pushes a managed pointer to a local or argument slot: the address of its value's bytes, which for a primitive of width
 * bytes narrower than int32 (width 0 otherwise) are the low-order bytes of the slot's int32, at its end on a big-endian
 * host. */
static void iron_stack_push_slot_byref(iron_eval_stack_t *stack, iron_stack_value_t *slot, iron_u32 width)
{
    iron_stack_value_t value;

    memset(&value, 0, sizeof(value));
    value.type = IRON_VAL_BYREF;
    if (slot->type == IRON_VAL_VALUETYPE) {
        value.value.byref.ptr = slot->value.obj;
    } else if (width != 0 && iron_host_endian() == IRON_ENDIAN_BIG) {
        value.value.byref.ptr = (iron_u8 *)&slot->value.i32 + sizeof(slot->value.i32) - width;
    } else {
        value.value.byref.ptr = &slot->value;
    }
    value.value.byref.stack_slot = slot;
    iron_stack_push(stack, value);
}

static void iron_stack_push_method_ptr(iron_eval_stack_t *stack, iron_runtime_method_t *method)
{
    iron_stack_value_t value;

    memset(&value, 0, sizeof(value));
    value.type = IRON_VAL_METHOD_PTR;
    value.value.ptr = method;
    iron_stack_push(stack, value);
}

void iron_stack_push_obj(iron_eval_stack_t *stack, void *obj)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_OBJ;
    sv.value.obj = obj;
    iron_stack_push(stack, sv);
}

void iron_stack_push_null(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv;
    memset(&sv, 0, sizeof(sv));
    sv.type = IRON_VAL_OBJ;
    sv.value.obj = NULL;
    iron_stack_push(stack, sv);
}

iron_i32 iron_stack_pop_i32(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    switch (sv.type) {
        case IRON_VAL_I32: return sv.value.i32;
        case IRON_VAL_I64: return (iron_i32)sv.value.i64;
        case IRON_VAL_PTR: return (iron_i32)(iron_size)sv.value.ptr;
        default: return 0;
    }
}

iron_i64 iron_stack_pop_i64(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    switch (sv.type) {
        case IRON_VAL_I32: return (iron_i64)sv.value.i32;
        case IRON_VAL_I64: return sv.value.i64;
        case IRON_VAL_PTR: return (iron_i64)(intptr_t)sv.value.ptr;
        default: return 0;
    }
}

iron_f32 iron_stack_pop_f32(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    return (sv.type == IRON_VAL_F32) ? sv.value.f32 : (iron_f32)sv.value.f64;
}

iron_f64 iron_stack_pop_f64(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    return (sv.type == IRON_VAL_F64) ? sv.value.f64 : (iron_f64)sv.value.f32;
}

void *iron_stack_pop_ptr(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    return sv.value.ptr;
}

void *iron_stack_pop_obj(iron_eval_stack_t *stack)
{
    iron_stack_value_t sv = iron_stack_pop(stack);
    return sv.value.obj;
}

/* ============================================================================
 * Execution Context
 * ============================================================================ */

static iron_result_t initialize_execution_synchronization(iron_exec_context_t *ctx)
{
    iron_tls_key_t *thread_tls;
    iron_mutex_t *thread_lock;
    iron_mutex_t *execution_lock;
    iron_result_t result;

    thread_tls = (iron_tls_key_t *)iron_alloc(ctx->allocator, sizeof(*thread_tls));
    thread_lock = (iron_mutex_t *)iron_alloc(ctx->allocator, sizeof(*thread_lock));
    execution_lock = (iron_mutex_t *)iron_alloc(ctx->allocator, sizeof(*execution_lock));
    if (!thread_tls || !thread_lock || !execution_lock) {
        if (thread_tls) {
            iron_free(ctx->allocator, thread_tls, sizeof(*thread_tls));
        }
        if (thread_lock) {
            iron_free(ctx->allocator, thread_lock, sizeof(*thread_lock));
        }
        if (execution_lock) {
            iron_free(ctx->allocator, execution_lock, sizeof(*execution_lock));
        }
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate execution synchronization state");
    }

    memset(thread_tls, 0, sizeof(*thread_tls));
    memset(thread_lock, 0, sizeof(*thread_lock));
    memset(execution_lock, 0, sizeof(*execution_lock));

    result = iron_tls_create(thread_tls);
    if (!IRON_RESULT_OK(result)) {
        goto synchronization_failed;
    }

    result = iron_mutex_init(thread_lock);
    if (!IRON_RESULT_OK(result)) {
        iron_tls_destroy(thread_tls);
        goto synchronization_failed;
    }

    result = iron_mutex_init(execution_lock);
    if (!IRON_RESULT_OK(result)) {
        iron_mutex_destroy(thread_lock);
        iron_tls_destroy(thread_tls);
        goto synchronization_failed;
    }

    ctx->thread_tls = thread_tls;
    ctx->thread_lock = thread_lock;
    ctx->execution_lock = execution_lock;
    return IRON_SUCCESS;

synchronization_failed:
    iron_free(ctx->allocator, execution_lock, sizeof(*execution_lock));
    iron_free(ctx->allocator, thread_lock, sizeof(*thread_lock));
    iron_free(ctx->allocator, thread_tls, sizeof(*thread_tls));
    return result;
}

static void destroy_execution_synchronization(iron_exec_context_t *ctx)
{
    if (ctx->execution_lock) {
        iron_mutex_destroy((iron_mutex_t *)ctx->execution_lock);
        iron_free(ctx->allocator, ctx->execution_lock, sizeof(iron_mutex_t));
        ctx->execution_lock = NULL;
    }
    if (ctx->thread_lock) {
        iron_mutex_destroy((iron_mutex_t *)ctx->thread_lock);
        iron_free(ctx->allocator, ctx->thread_lock, sizeof(iron_mutex_t));
        ctx->thread_lock = NULL;
    }
    if (ctx->thread_tls) {
        iron_tls_destroy((iron_tls_key_t *)ctx->thread_tls);
        iron_free(ctx->allocator, ctx->thread_tls, sizeof(iron_tls_key_t));
        ctx->thread_tls = NULL;
    }
}

/* The intern table hashes and compares strings by their characters. */
static iron_u32 interned_string_hash(const void *key, iron_size key_size)
{
    void *string;

    (void)key_size;
    memcpy(&string, key, sizeof(string));
    return iron_hash_bytes(iron_string_get_chars(string), (iron_size)iron_string_get_length(string) * sizeof(iron_u16));
}

static iron_bool interned_string_equal(const void *left_key, const void *right_key, iron_size key_size)
{
    void *left;
    void *right;
    iron_u32 length;

    (void)key_size;
    memcpy(&left, left_key, sizeof(left));
    memcpy(&right, right_key, sizeof(right));
    length = iron_string_get_length(left);
    return length == iron_string_get_length(right) &&
           memcmp(iron_string_get_chars(left), iron_string_get_chars(right), (iron_size)length * sizeof(iron_u16)) == 0;
}

void *iron_exec_find_interned_string(iron_exec_context_t *ctx, void *string)
{
    iron_gc_handle_t *handle;

    if (!ctx || !string || !iron_hashmap_get(&ctx->interned_strings, &string, &handle)) {
        return NULL;
    }
    return iron_gc_handle_get_target(handle);
}

void *iron_exec_intern_string(iron_exec_context_t *ctx, void *string)
{
    iron_gc_handle_t *handle;
    void *interned;

    interned = iron_exec_find_interned_string(ctx, string);
    if (interned || !ctx || !string) {
        return interned ? interned : string;
    }
    /* Neither the handle nor the table entry allocates managed memory, so string needs no other root here. */
    handle = iron_gc_handle_alloc(&ctx->gc, string, IRON_GC_HANDLE_NORMAL);
    if (handle && !iron_hashmap_set(&ctx->interned_strings, &string, &handle)) {
        iron_gc_handle_free(&ctx->gc, handle);
    }
    return string;
}

iron_result_t iron_exec_create(iron_exec_context_t **out_ctx, iron_domain_t *domain, const iron_exec_config_t *config)
{
    iron_exec_context_t *ctx;
    iron_thread_context_t *main_thread;
    iron_allocator_t *alloc;

    if (!out_ctx || !domain) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }

    alloc = domain->allocator;
    ctx = (iron_exec_context_t *)iron_alloc(alloc, sizeof(iron_exec_context_t));
    if (!ctx) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate exec context");
    }

    memset(ctx, 0, sizeof(iron_exec_context_t));
    /* One execution context per domain: the per-method caches and the statics of the domain's types belong to it. */
    if (!iron_domain_bind_context(domain, ctx)) {
        iron_free(alloc, ctx, sizeof(iron_exec_context_t));
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "The domain already has an execution context");
    }
    ctx->allocator = alloc;
    ctx->domain = domain;
    ctx->next_thread_id = 2;
    ctx->engine = config ? config->engine : IRON_EXEC_ENGINE_IR;
    ctx->ir_stack_limit = config && config->stack_limit != 0 ? config->stack_limit : IRON_EXEC_DEFAULT_STACK_LIMIT;
    domain->method_ir_release = iron_ir_release_method;

    /* Initialize internal call table */
    iron_hashmap_init(&ctx->internal_calls, alloc,
                      sizeof(const char*), sizeof(iron_internal_call_fn),
                      iron_hash_string, iron_string_eq);
    iron_hashmap_init(&ctx->interned_strings, alloc, sizeof(void *), sizeof(iron_gc_handle_t *), interned_string_hash, interned_string_equal);

    {
        iron_result_t synchronization_result;

        synchronization_result = initialize_execution_synchronization(ctx);
        if (!IRON_RESULT_OK(synchronization_result)) {
            iron_hashmap_destroy(&ctx->internal_calls);
            iron_hashmap_destroy(&ctx->interned_strings);
            iron_domain_unbind_context(domain, ctx);
            iron_free(alloc, ctx, sizeof(iron_exec_context_t));
            return synchronization_result;
        }
    }

    /* Create main thread context */
    main_thread = (iron_thread_context_t *)iron_alloc(alloc, sizeof(iron_thread_context_t));
    if (!main_thread) {
        destroy_execution_synchronization(ctx);
        iron_hashmap_destroy(&ctx->internal_calls);
        iron_hashmap_destroy(&ctx->interned_strings);
        iron_domain_unbind_context(domain, ctx);
        iron_free(alloc, ctx, sizeof(iron_exec_context_t));
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate main thread");
    }

    memset(main_thread, 0, sizeof(iron_thread_context_t));
    main_thread->exec_ctx = ctx;
    main_thread->allocator = alloc;
    main_thread->thread_id = 1;
    main_thread->name = "Main";
    main_thread->state = IRON_THREAD_RUNNING;
    iron_arena_init(&main_thread->frame_arena, alloc, 4096);

    /* Initialize evaluation stack */
    iron_stack_init(&main_thread->eval_stack, alloc, IRON_EVAL_STACK_CAPACITY);

    ctx->main_thread = main_thread;
    ctx->current_thread = main_thread;
    iron_tls_set((iron_tls_key_t *)ctx->thread_tls, main_thread);

    /* Initialize GC */
    {
        iron_result_t gc_res = main_thread->eval_stack.data ? iron_gc_init(&ctx->gc, ctx, config ? &config->gc : NULL)
                                                            : IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the evaluation stack");
        if (!IRON_RESULT_OK(gc_res)) {
            iron_stack_destroy(&main_thread->eval_stack, alloc);
            main_thread->frame_arena.base.vt->destroy(&main_thread->frame_arena.base);
            iron_free(alloc, main_thread, sizeof(iron_thread_context_t));
            destroy_execution_synchronization(ctx);
            iron_hashmap_destroy(&ctx->internal_calls);
            iron_hashmap_destroy(&ctx->interned_strings);
            iron_domain_unbind_context(domain, ctx);
            iron_free(alloc, ctx, sizeof(iron_exec_context_t));
            return gc_res;
        }
    }

    *out_ctx = ctx;
    return IRON_SUCCESS;
}

iron_thread_context_t *iron_exec_get_current_thread(iron_exec_context_t *ctx)
{
    iron_thread_context_t *thread;

    if (!ctx || !ctx->thread_tls) {
        return NULL;
    }

    thread = (iron_thread_context_t *)iron_tls_get((iron_tls_key_t *)ctx->thread_tls);
    return thread ? thread : ctx->main_thread;
}

iron_thread_context_t *iron_exec_find_managed_thread(iron_exec_context_t *ctx, void *managed_thread)
{
    iron_thread_context_t *found;
    iron_u32 index;

    if (!ctx || !managed_thread || !ctx->thread_lock) {
        return NULL;
    }

    found = NULL;
    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    if (ctx->main_thread && ctx->main_thread->managed_thread == managed_thread) {
        found = ctx->main_thread;
    }
    for (index = 0; !found && index < ctx->thread_count; index++) {
        if (ctx->threads[index] && ctx->threads[index]->managed_thread == managed_thread) {
            found = ctx->threads[index];
        }
    }
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
    return found;
}

/* Every acquisition of the execution lock goes through here, so a thread handing the lock over can see that another
 * one is waiting (execution_waiters) and when it has taken the lock (execution_turns). */
static void execution_lock_acquire(iron_exec_context_t *ctx)
{
    iron_atomic_inc_i32(&ctx->execution_waiters);
    iron_mutex_lock((iron_mutex_t *)ctx->execution_lock);
    iron_atomic_dec_i32(&ctx->execution_waiters);
    iron_atomic_inc_i32(&ctx->execution_turns);
}

iron_bool iron_exec_enter_execution_as(iron_thread_context_t *thread)
{
    if (!thread || thread->owns_execution_lock || !thread->exec_ctx || !thread->exec_ctx->execution_lock) {
        return IRON_FALSE;
    }

    execution_lock_acquire(thread->exec_ctx);
    thread->owns_execution_lock = IRON_TRUE;
    return IRON_TRUE;
}

void iron_exec_yield_execution(iron_thread_context_t *thread)
{
    iron_exec_context_t *ctx;
    iron_i32 turn;

    if (!thread || !thread->owns_execution_lock) {
        return;
    }
    ctx = thread->exec_ctx;
    if (iron_atomic_load_i32(&ctx->execution_waiters) == 0) {
        return;
    }

    /* A mutex does not hand itself over: the releasing thread usually takes it back before the woken waiter runs. Stay
     * out until another thread has had its turn, or nobody waits any more. */
    turn = iron_atomic_load_i32(&ctx->execution_turns);
    thread->owns_execution_lock = IRON_FALSE;
    iron_mutex_unlock((iron_mutex_t *)ctx->execution_lock);
    while (iron_atomic_load_i32(&ctx->execution_waiters) != 0 && iron_atomic_load_i32(&ctx->execution_turns) == turn) {
        iron_thread_yield();
    }
    execution_lock_acquire(ctx);
    thread->owns_execution_lock = IRON_TRUE;
}

void iron_exec_leave_execution_as(iron_thread_context_t *thread, iron_bool acquired)
{
    if (acquired && thread && thread->owns_execution_lock) {
        thread->owns_execution_lock = IRON_FALSE;
        iron_mutex_unlock((iron_mutex_t *)thread->exec_ctx->execution_lock);
    }
}

iron_bool iron_exec_enter_execution(iron_exec_context_t *ctx)
{
    return ctx && ctx->execution_lock ? iron_exec_enter_execution_as(iron_exec_get_current_thread(ctx)) : IRON_FALSE;
}

void iron_exec_leave_execution(iron_exec_context_t *ctx, iron_bool acquired)
{
    if (acquired && ctx && ctx->execution_lock) {
        iron_exec_leave_execution_as(iron_exec_get_current_thread(ctx), acquired);
    }
}

iron_bool iron_exec_suspend_execution(iron_exec_context_t *ctx)
{
    iron_thread_context_t *thread;

    if (!ctx || !ctx->execution_lock) {
        return IRON_FALSE;
    }

    thread = iron_exec_get_current_thread(ctx);
    if (!thread || !thread->owns_execution_lock) {
        return IRON_FALSE;
    }

    thread->owns_execution_lock = IRON_FALSE;
    iron_mutex_unlock((iron_mutex_t *)ctx->execution_lock);
    return IRON_TRUE;
}

void iron_exec_resume_execution(iron_exec_context_t *ctx, iron_bool suspended)
{
    iron_thread_context_t *thread;

    if (!ctx || !ctx->execution_lock || !suspended) {
        return;
    }

    thread = iron_exec_get_current_thread(ctx);
    if (thread && !thread->owns_execution_lock) {
        execution_lock_acquire(ctx);
        thread->owns_execution_lock = IRON_TRUE;
    }
}

static iron_result_t add_thread_context(iron_exec_context_t *ctx, iron_thread_context_t *thread)
{
    iron_thread_context_t **threads;
    iron_u32 capacity;

    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    if (ctx->thread_count == ctx->thread_capacity) {
        capacity = ctx->thread_capacity ? ctx->thread_capacity * 2 : 4;
        threads = (iron_thread_context_t **)iron_realloc(ctx->allocator,
                                                         ctx->threads,
                                                         (iron_size)ctx->thread_capacity * sizeof(*threads),
                                                         (iron_size)capacity * sizeof(*threads));
        if (!threads) {
            iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to grow the managed thread list");
        }

        ctx->threads = threads;
        ctx->thread_capacity = capacity;
    }

    ctx->threads[ctx->thread_count++] = thread;
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
    return IRON_SUCCESS;
}

/* Takes thread off ctx->stopped_threads, if it is there. Called with ctx->thread_lock held. */
static void unlink_stopped_thread(iron_exec_context_t *ctx, iron_thread_context_t *thread)
{
    iron_thread_context_t **link;

    for (link = &ctx->stopped_threads; *link; link = &(*link)->next_stopped) {
        if (*link == thread) {
            *link = thread->next_stopped;
            thread->next_stopped = NULL;
            return;
        }
    }
}

static void remove_thread_context(iron_exec_context_t *ctx, iron_thread_context_t *thread)
{
    iron_u32 index;

    if (!ctx || !ctx->thread_lock) {
        return;
    }

    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    for (index = 0; index < ctx->thread_count; index++) {
        if (ctx->threads[index] == thread) {
            ctx->thread_count--;
            ctx->threads[index] = ctx->threads[ctx->thread_count];
            break;
        }
    }
    unlink_stopped_thread(ctx, thread);
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
}

static iron_result_t allocate_thread_context(iron_thread_context_t **out_thread, iron_exec_context_t *ctx)
{
    iron_thread_context_t *thread;
    iron_result_t result;

    if (!out_thread || !ctx) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid managed thread context arguments");
    }

    thread = (iron_thread_context_t *)iron_alloc(ctx->allocator, sizeof(*thread));
    if (!thread) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a managed thread context");
    }

    memset(thread, 0, sizeof(*thread));
    thread->exec_ctx = ctx;
    thread->allocator = ctx->allocator;
    thread->thread_id = ctx->next_thread_id++;
    thread->state = IRON_THREAD_CREATED;
    thread->execution_result = IRON_SUCCESS;
    iron_arena_init(&thread->frame_arena, ctx->allocator, 4096);
    iron_stack_init(&thread->eval_stack, ctx->allocator, IRON_EVAL_STACK_CAPACITY);

    result = thread->eval_stack.data ? add_thread_context(ctx, thread)
                                     : IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the evaluation stack");
    if (!IRON_RESULT_OK(result)) {
        iron_stack_destroy(&thread->eval_stack, ctx->allocator);
        thread->frame_arena.base.vt->destroy(&thread->frame_arena.base);
        iron_free(ctx->allocator, thread, sizeof(*thread));
        return result;
    }

    *out_thread = thread;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_create(iron_thread_context_t **out_thread,
                                 iron_exec_context_t *ctx,
                                 iron_runtime_method_t *start_method,
                                 void *parameter)
{
    iron_thread_context_t *thread;
    iron_result_t result;

    if (!start_method) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "A managed thread requires a start method");
    }

    result = allocate_thread_context(&thread, ctx);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    thread->start_method = start_method;
    thread->start_parameter = parameter;
    thread->start_has_parameter = start_method->param_count != 0;
    *out_thread = thread;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_create_delegate(iron_thread_context_t **out_thread,
                                          iron_exec_context_t *ctx,
                                          void *managed_thread,
                                          void *start_delegate,
                                          void *parameter,
                                          iron_bool has_parameter)
{
    iron_thread_context_t *thread;
    iron_result_t result;

    if (!managed_thread || !start_delegate) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "A managed thread requires an object and a start delegate");
    }

    result = allocate_thread_context(&thread, ctx);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    thread->managed_thread = managed_thread;
    thread->start_delegate = start_delegate;
    thread->start_parameter = parameter;
    thread->start_has_parameter = has_parameter;
    *out_thread = thread;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_set_max_stack_size(iron_thread_context_t *thread, iron_size bytes)
{
    if (!thread) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid managed thread context");
    }
    if (iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) != IRON_THREAD_CREATED) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "The stack size of a started thread cannot change");
    }
    thread->max_stack_size = bytes != 0 && bytes < IRON_EXEC_MIN_THREAD_STACK ? IRON_EXEC_MIN_THREAD_STACK : bytes;
    return IRON_SUCCESS;
}

static void *managed_thread_entry(void *argument)
{
    iron_thread_context_t *thread;
    iron_stack_value_t result_value;

    thread = (iron_thread_context_t *)argument;
    iron_tls_set((iron_tls_key_t *)thread->exec_ctx->thread_tls, thread);
    iron_atomic_store_i32((volatile iron_i32 *)&thread->state, IRON_THREAD_RUNNING);
    memset(&result_value, 0, sizeof(result_value));
    result_value.type = IRON_VAL_VOID;

    if (thread->runtime_run) {
        thread->runtime_run(thread, thread->runtime_argument);
    } else if (thread->start_delegate) {
        thread->execution_result = iron_exec_invoke_delegate(thread,
                                                              thread->start_delegate,
                                                              thread->start_parameter,
                                                              thread->start_has_parameter,
                                                              &result_value);
    } else if (thread->start_method) {
        iron_stack_value_t method_argument;

        memset(&method_argument, 0, sizeof(method_argument));
        method_argument.type = IRON_VAL_OBJ;
        method_argument.value.obj = thread->start_parameter;
        thread->execution_result = iron_exec_method(thread->exec_ctx,
                                                     thread->start_method,
                                                     thread->start_has_parameter ? &method_argument : NULL,
                                                     thread->start_has_parameter ? 1 : 0,
                                                     &result_value);
    }

    if (thread->execution_result.error == IRON_ERR_EXCEPTION && thread->exception_state.current_exception) {
        iron_exec_fail_unhandled(thread, thread->exception_state.current_exception);
    }

    /* A finished thread's context outlives it (Join and IsAlive look it up); it must not keep the start delegate,
     * its closure, a pending exception or its evaluation stack and frame memory. Collections read these roots under
     * the execution lock. */
    {
        iron_bool acquired;

        acquired = iron_exec_enter_execution(thread->exec_ctx);
        thread->start_delegate = NULL;
        thread->start_parameter = NULL;
        thread->exception_state.current_exception = NULL;
        iron_stack_destroy(&thread->eval_stack, thread->allocator);
        thread->frame_arena.base.vt->destroy(&thread->frame_arena.base);
        iron_ir_thread_destroy(thread);
        iron_thread_statics_release(thread->exec_ctx->domain, thread);
        iron_exec_leave_execution(thread->exec_ctx, acquired);
    }

    /* Listed before the IRON_THREAD_STOPPED store: a joiner waits for that store and then joins the native thread
     * while holding thread_lock, so nothing after it may take that lock. */
    iron_mutex_lock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    thread->next_stopped = thread->exec_ctx->stopped_threads;
    thread->exec_ctx->stopped_threads = thread;
    iron_mutex_unlock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    iron_atomic_store_i32((volatile iron_i32 *)&thread->state, IRON_THREAD_STOPPED);
    iron_tls_set((iron_tls_key_t *)thread->exec_ctx->thread_tls, NULL);
    return thread;
}

/* Joins the native thread of a context that has reached IRON_THREAD_STOPPED; managed_thread_entry only returns after
 * that store, so the join does not wait for managed code. A native thread that is never joined keeps its stack mapped,
 * so this also runs for every stopped thread before a new one starts. Called with ctx->thread_lock held, which
 * serializes native_joined, the joins and the detaches of iron_exec_abandon. */
static iron_result_t join_stopped_native_thread(iron_thread_context_t *thread)
{
    iron_result_t result;

    if (thread->native_joined) {
        return IRON_SUCCESS;
    }
    result = iron_thread_join((iron_thread_t *)thread->native_thread, NULL);
    if (IRON_RESULT_OK(result)) {
        thread->native_joined = IRON_TRUE;
    }
    return result;
}

/* Joins the native threads of the stopped threads nobody joined yet, so a program that starts threads and never joins
 * them keeps a bounded number of native stacks. A thread that has not stored IRON_THREAD_STOPPED yet (it lists itself
 * just before) or whose start has not published its native handle stays listed for the next call. */
static void join_stopped_native_threads(iron_exec_context_t *ctx)
{
    iron_thread_context_t *thread;
    iron_thread_context_t *pending = NULL;

    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    thread = ctx->stopped_threads;
    ctx->stopped_threads = NULL;
    while (thread) {
        iron_thread_context_t *next = thread->next_stopped;

        thread->next_stopped = NULL;
        if (!thread->native_thread || iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) != IRON_THREAD_STOPPED) {
            thread->next_stopped = pending;
            pending = thread;
        } else {
            (void)join_stopped_native_thread(thread);
        }
        thread = next;
    }
    ctx->stopped_threads = pending;
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
}

iron_result_t iron_thread_ctx_start(iron_thread_context_t *thread)
{
    iron_thread_t *native_thread;
    iron_result_t result;

    iron_mutex_t *thread_lock;

    if (!thread || !thread->exec_ctx) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid managed thread context");
    }
    native_thread = (iron_thread_t *)iron_alloc(thread->allocator, sizeof(*native_thread));
    if (!native_thread) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate the native thread handle");
    }
    memset(native_thread, 0, sizeof(*native_thread));

    join_stopped_native_threads(thread->exec_ctx);
    /* native_thread is published under thread_lock, which the host's iron_exec_wait_foreground_threads holds without
     * the execution lock; a context in IRON_THREAD_RUNNING without native_thread is still starting. */
    thread_lock = (iron_mutex_t *)thread->exec_ctx->thread_lock;
    iron_mutex_lock(thread_lock);
    if (thread->native_thread || !iron_atomic_cas_i32((volatile iron_i32 *)&thread->state, IRON_THREAD_CREATED, IRON_THREAD_RUNNING)) {
        iron_mutex_unlock(thread_lock);
        iron_free(thread->allocator, native_thread, sizeof(*native_thread));
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "A managed thread can only be started once");
    }
    iron_mutex_unlock(thread_lock);

    result = iron_thread_start(native_thread, managed_thread_entry, thread, thread->max_stack_size);
    iron_mutex_lock(thread_lock);
    if (IRON_RESULT_OK(result)) {
        thread->native_thread = native_thread;
    } else {
        iron_atomic_store_i32((volatile iron_i32 *)&thread->state, IRON_THREAD_CREATED);
    }
    iron_mutex_unlock(thread_lock);
    if (!IRON_RESULT_OK(result)) {
        iron_free(thread->allocator, native_thread, sizeof(*native_thread));
    }
    return result;
}

iron_result_t iron_exec_start_runtime_thread(iron_exec_context_t *ctx, iron_runtime_thread_fn run, void *argument, iron_thread_context_t **out_thread)
{
    iron_thread_context_t *thread;
    iron_result_t result;

    if (!run || !out_thread) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "A runtime thread requires a function");
    }
    result = allocate_thread_context(&thread, ctx);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    thread->runtime_thread = IRON_TRUE;
    thread->runtime_run = run;
    thread->runtime_argument = argument;
    iron_atomic_store_i32(&thread->background, 1);
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
    result = iron_thread_ctx_start(thread);
    if (!IRON_RESULT_OK(result)) {
        iron_thread_destroy(thread);
        return result;
    }
    *out_thread = thread;
    return IRON_SUCCESS;
}

iron_result_t iron_thread_ctx_join(iron_thread_context_t *thread, iron_u32 timeout_ms)
{
    iron_bool execution_suspended;
    iron_bool started;
    iron_u64 deadline;
    iron_result_t result;

    if (!thread) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "The managed thread has not been started");
    }
    iron_mutex_lock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    started = thread->native_thread != NULL;
    iron_mutex_unlock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    if (!started) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "The managed thread has not been started");
    }
    if (thread == iron_exec_get_current_thread(thread->exec_ctx)) {
        return IRON_ERROR(IRON_ERR_DEADLOCK, "A managed thread cannot join itself");
    }

    deadline = timeout_ms == UINT32_MAX ? UINT64_MAX : iron_platform_monotonic_milliseconds() + timeout_ms;
    execution_suspended = iron_exec_suspend_execution(thread->exec_ctx);
    while (iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) != IRON_THREAD_STOPPED) {
        if (deadline != UINT64_MAX && iron_platform_monotonic_milliseconds() >= deadline) {
            iron_exec_resume_execution(thread->exec_ctx, execution_suspended);
            return IRON_ERROR(IRON_ERR_TIMEOUT, "The managed thread join operation timed out");
        }

        iron_thread_sleep(1);
    }

    iron_mutex_lock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    result = join_stopped_native_thread(thread);
    iron_mutex_unlock((iron_mutex_t *)thread->exec_ctx->thread_lock);
    iron_exec_resume_execution(thread->exec_ctx, execution_suspended);
    return result;
}

void iron_thread_destroy(iron_thread_context_t *thread)
{
    iron_exec_context_t *ctx;

    if (!thread || thread == thread->exec_ctx->main_thread) {
        return;
    }

    ctx = thread->exec_ctx;
    if (thread->native_thread && !thread->native_joined) {
        (void)iron_thread_ctx_join(thread, UINT32_MAX);
    }
    if (thread->native_thread) {
        iron_free(thread->allocator, thread->native_thread, sizeof(iron_thread_t));
    }

    remove_thread_context(ctx, thread);
    iron_ir_thread_destroy(thread);
    iron_thread_statics_release(ctx->domain, thread);
    iron_stack_destroy(&thread->eval_stack, thread->allocator);
    thread->frame_arena.base.vt->destroy(&thread->frame_arena.base);
    iron_free(thread->allocator, thread, sizeof(*thread));
}

iron_result_t iron_exec_thread_set_background(iron_exec_context_t *ctx, void *managed_thread, iron_bool background)
{
    iron_thread_context_t *thread = iron_exec_find_managed_thread(ctx, managed_thread);

    if (!thread) {
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "The managed thread has not been started");
    }
    iron_atomic_store_i32(&thread->background, background ? 1 : 0);
    return IRON_SUCCESS;
}

iron_result_t iron_exec_thread_get_background(iron_exec_context_t *ctx, void *managed_thread, iron_bool *background)
{
    iron_thread_context_t *thread = iron_exec_find_managed_thread(ctx, managed_thread);

    if (!thread || !background) {
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "The managed thread has not been started");
    }
    *background = iron_atomic_load_i32(&thread->background) != 0;
    return IRON_SUCCESS;
}

iron_bool iron_exec_wait_foreground_threads(iron_exec_context_t *ctx)
{
    iron_bool background_running;

    if (!ctx || !ctx->thread_lock) {
        return IRON_FALSE;
    }
    for (;;) {
        iron_thread_context_t *waited = NULL;
        iron_bool starting = IRON_FALSE;
        iron_u32 index;

        /* A foreground thread may start others before it ends, so the list is scanned again after each join. */
        background_running = IRON_FALSE;
        iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
        for (index = 0; index < ctx->thread_count; index++) {
            iron_thread_context_t *thread = ctx->threads[index];

            if (!thread || thread->native_joined || thread->runtime_thread) {
                continue;
            }
            if (!thread->native_thread) {
                starting = starting || (iron_atomic_load_i32(&thread->background) == 0 &&
                                        iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) == IRON_THREAD_RUNNING);
                continue;
            }
            if (iron_atomic_load_i32(&thread->background) == 0) {
                waited = thread;
                break;
            }
            background_running = background_running ||
                                 iron_atomic_load_i32((const volatile iron_i32 *)&thread->state) != IRON_THREAD_STOPPED;
        }
        iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
        if (waited) {
            (void)iron_thread_ctx_join(waited, UINT32_MAX);
        } else if (starting) {
            iron_thread_sleep(1);
        } else {
            return background_running;
        }
    }
}

void iron_exec_abandon(iron_exec_context_t *ctx)
{
    iron_u32 index;

    if (!ctx) {
        return;
    }
    (void)iron_exec_enter_execution(ctx);
    /* The threads still running are never joined: detached, the system releases each when it ends or the process
     * exits, and none is left joinable (ThreadSanitizer reports those as leaked). */
    iron_mutex_lock((iron_mutex_t *)ctx->thread_lock);
    for (index = 0; index < ctx->thread_count; index++) {
        iron_thread_context_t *thread = ctx->threads[index];

        if (thread && thread->native_thread && !thread->native_joined &&
            IRON_RESULT_OK(iron_thread_detach((iron_thread_t *)thread->native_thread))) {
            thread->native_joined = IRON_TRUE;
        }
    }
    iron_mutex_unlock((iron_mutex_t *)ctx->thread_lock);
}

void iron_exec_destroy(iron_exec_context_t *ctx)
{
    iron_internal_method_cache_entry_t *entry;
    iron_internal_method_cache_entry_t *next;

    if (!ctx) {
        return;
    }

    iron_gc_finalizer_stop(&ctx->gc);
    while (ctx->thread_count != 0) {
        iron_thread_destroy(ctx->threads[ctx->thread_count - 1]);
    }
    if (ctx->threads) {
        iron_free(ctx->allocator, ctx->threads, (iron_size)ctx->thread_capacity * sizeof(*ctx->threads));
        ctx->threads = NULL;
    }

    entry = (iron_internal_method_cache_entry_t *)ctx->resolved_internal_methods;
    while (entry) {
        next = entry->next;
        iron_free(ctx->allocator, entry, sizeof(iron_internal_method_cache_entry_t));
        entry = next;
    }

    iron_gc_shutdown(&ctx->gc);
    if (ctx->main_thread) {
        iron_ir_thread_destroy(ctx->main_thread);
        iron_thread_statics_release(ctx->domain, ctx->main_thread);
        iron_stack_destroy(&ctx->main_thread->eval_stack, ctx->allocator);
        ctx->main_thread->frame_arena.base.vt->destroy(&ctx->main_thread->frame_arena.base);
        iron_free(ctx->allocator, ctx->main_thread, sizeof(iron_thread_context_t));
    }

    destroy_execution_synchronization(ctx);
    iron_hashmap_destroy(&ctx->internal_calls);
    iron_hashmap_destroy(&ctx->interned_strings);
    iron_domain_unbind_context(ctx->domain, ctx);
    iron_free(ctx->allocator, ctx, sizeof(iron_exec_context_t));
}

/* ============================================================================
 * Internal Call Registration
 * ============================================================================ */

iron_result_t iron_register_internal_call(iron_exec_context_t *ctx,
                                          const char *type_name,
                                          const char *method_name,
                                          const char *signature,
                                          iron_internal_call_fn fn)
{
    char key[IRON_INTERNAL_CALL_KEY_SIZE];
    const char *key_ptr;

    if (!ctx || !type_name || !method_name || !fn) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }

    if (!format_internal_call_key(key, sizeof(key), NULL, type_name, method_name, signature ? signature : "")) {
        return IRON_ERROR(IRON_ERR_BUFFER_OVERFLOW, "Internal call name is too long");
    }

    key_ptr = iron_intern_cstr(&ctx->domain->interner, key);
    if (!key_ptr || !iron_hashmap_set(&ctx->internal_calls, &key_ptr, &fn)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to register internal call");
    }

    return IRON_SUCCESS;
}

iron_result_t iron_register_internal_calls(iron_exec_context_t *ctx,
                                           const iron_internal_call_t *calls,
                                           iron_u32 count)
{
    iron_u32 i;
    iron_result_t result;

    for (i = 0; i < count; i++) {
        result = iron_register_internal_call(ctx, calls[i].type_name,
                                             calls[i].method_name,
                                             calls[i].signature,
                                             calls[i].fn);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }

    return IRON_SUCCESS;
}

iron_bool iron_internal_call_key(iron_runtime_method_t *method, char *key, iron_size key_size)
{
    char signature[IRON_INTERNAL_CALL_SIGNATURE_SIZE];
    const char *namespace_;
    const char *type_name;
    const iron_runtime_type_t *definition;
    iron_assembly_t *assembly;
    iron_method_def_row_t method_row;
    const iron_u8 *signature_data;
    iron_u32 signature_size;

    if (!method || !key || key_size == 0) {
        return IRON_FALSE;
    }

    /* The TypeDef's full name (it carries the enclosing type of nested types); a generic instance binds through its
     * definition, constructed types having no stored name. */
    namespace_ = NULL;
    type_name = "";
    definition = method->declaring_type && method->declaring_type->generic_definition ? method->declaring_type->generic_definition
                                                                                      : method->declaring_type;
    if (definition) {
        if (definition->full_name) {
            type_name = definition->full_name;
        } else if (definition->name) {
            namespace_ = definition->namespace_;
            type_name = definition->name;
        }
    }

    assembly = method->declaring_type && method->declaring_type->module ? method->declaring_type->module->assembly : NULL;
    return assembly && IRON_TOKEN_TABLE(method->token) == IRON_TABLE_METHOD_DEF &&
           IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, method->token, &method_row)) && method_row.signature != 0 &&
           IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, method_row.signature, &signature_data, &signature_size)) &&
           build_signature_string_with_metadata(&assembly->metadata, signature_data, signature_size, signature, sizeof(signature)) &&
           format_internal_call_key(key, key_size, namespace_, type_name, method->name ? method->name : "", signature);
}

iron_internal_call_fn iron_lookup_internal_call(iron_exec_context_t *ctx,
                                                iron_runtime_method_t *method)
{
    char key[IRON_INTERNAL_CALL_KEY_SIZE];
    const char *key_ptr;
    iron_internal_call_fn fn = NULL;

    if (method && method->internal_call) {
        return method->internal_call;
    }
    /* Internal calls bind by exact signature: a same-named entry with other parameters is a different method. */
    if (!ctx || !iron_internal_call_key(method, key, sizeof(key))) {
        return NULL;
    }
    IRON_TRACE_EXEC("Internal call lookup: %s", key);
    key_ptr = key;
    if (!iron_hashmap_get(&ctx->internal_calls, &key_ptr, &fn)) {
        return NULL;
    }
    method->internal_call = fn;
    return fn;
}

/* ============================================================================
 * Field Offset Resolution
 * ============================================================================ */

static iron_runtime_field_t *resolve_runtime_field_uncached(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_u32 field_token)
{
    iron_runtime_type_t **type_arguments;
    iron_runtime_type_t **method_arguments;
    iron_u32 type_argument_count;
    iron_u32 method_argument_count;

    if (!assembly || !assembly->module) {
        return NULL;
    }
    frame_generic_context(thread, &type_arguments, &type_argument_count, &method_arguments, &method_argument_count);
    return iron_field_resolve_token_in_context(assembly->module, field_token, type_arguments, type_argument_count, method_arguments,
                                               method_argument_count);
}

/* resolve_runtime_field_uncached, cached per calling method (token_cache.h). */
static iron_runtime_field_t *resolve_runtime_field(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_u32 field_token)
{
    iron_runtime_method_t *caller = thread && thread->current_frame ? thread->current_frame->method : NULL;
    const iron_token_cache_entry_t *entry = caller ? iron_token_cache_find(caller->token_cache, field_token, IRON_TOKEN_CACHE_FIELD) : NULL;
    iron_runtime_field_t *field;

    if (entry) {
        return (iron_runtime_field_t *)entry->value;
    }
    field = resolve_runtime_field_uncached(thread, assembly, field_token);
    if (caller) {
        iron_token_cache_store(&caller->token_cache, field_token, IRON_TOKEN_CACHE_FIELD, field, NULL);
    }
    return field;
}

static iron_runtime_field_t *bind_runtime_field(void *object, iron_value_type_t object_value_type, iron_runtime_field_t *definition_field)
{
    iron_runtime_type_t *runtime_type;
    iron_runtime_type_t *current_type;
    iron_u32 field_index;

    if (!object || object_value_type != IRON_VAL_OBJ || !definition_field) {
        return definition_field;
    }

    runtime_type = iron_gc_get_type(object);
    for (current_type = runtime_type; current_type; current_type = current_type->base_type) {
        for (field_index = 0; field_index < current_type->field_count; field_index++) {
            iron_runtime_field_t *candidate;

            candidate = current_type->fields[field_index];
            if (candidate && candidate->token == definition_field->token && candidate->declaring_type && definition_field->declaring_type &&
                candidate->declaring_type->module == definition_field->declaring_type->module) {
                return candidate;
            }
        }
    }

    return definition_field;
}

/* Whether field lies within the storage target designates (object is its address): an object, or the managed object
 * a pointer or byref points into when it is known, or the stack slot of a byref. An unmanaged pointer has no known
 * bound and is trusted, as IL that uses one is unverifiable. */
/* The managed object an address on the evaluation stack points into, or NULL when it points elsewhere (a stack slot,
 * unmanaged memory) or is not known. An IRON_VAL_PTR carries its owner, which every producer validated (ldflda below,
 * ldelema, pointer arithmetic), so the GC keeps that owner alive and no lookup is needed here; a byref to a value-type
 * local points at the box its slot holds. Other byrefs are looked up. */
static void *stack_value_owner(iron_exec_context_t *ctx, const iron_stack_value_t *target, const void *address)
{
    const iron_stack_value_t *slot;

    if (target->type == IRON_VAL_OBJ) {
        return target->value.obj;
    }
    if (target->type == IRON_VAL_PTR) {
        return target->value.interior.owner;
    }
    slot = (const iron_stack_value_t *)target->value.byref.stack_slot;
    if (slot && slot->type == IRON_VAL_VALUETYPE && slot->value.obj == target->value.byref.ptr) {
        return target->value.byref.ptr;
    }
    return iron_gc_object_containing(&ctx->gc, target->value.byref.ptr, address);
}

/* The owner of a pointer computed from one with owner: kept while the new address stays inside it (its end included),
 * so an IRON_VAL_PTR's owner always contains its address and the GC marks it. */
static void *derived_pointer_owner(void *owner, const void *address)
{
    uintptr_t start;

    if (!owner) {
        return NULL;
    }
    start = (uintptr_t)owner;
    return (uintptr_t)address >= start && (uintptr_t)address - start <= iron_gc_get_size(owner) ? owner : NULL;
}

/* Whether field lies inside the storage object (reached through target) belongs to; owner receives that storage's
 * managed object, NULL when it has none or it is unknown. */
static iron_bool instance_field_fits_object(iron_exec_context_t *ctx, const iron_stack_value_t *target, void *object, iron_runtime_field_t *field,
                                            void **owner_out)
{
    iron_size field_size;
    iron_size start;
    iron_size limit;
    void *owner;
    iron_string_builder_t names;

    *owner_out = NULL;
    if (!object || !field || !iron_field_get_type(field)) {
        return IRON_FALSE;
    }

    field_size = iron_type_storage_size(iron_field_get_type(field));
    owner = stack_value_owner(ctx, target, object);
    *owner_out = owner;
    if (owner) {
        start = (iron_size)((iron_u8 *)object - (iron_u8 *)owner);
        limit = iron_gc_get_size(owner);
    } else if (target->type == IRON_VAL_BYREF && target->value.byref.stack_slot &&
               ((const iron_stack_value_t *)target->value.byref.stack_slot)->type != IRON_VAL_VALUETYPE) {
        start = 0;
        limit = sizeof(iron_value_t);
    } else {
        return IRON_TRUE;
    }
    if (start <= limit && (iron_size)field->offset <= limit - start && field_size <= limit - start - field->offset) {
        return IRON_TRUE;
    }
    if (!owner) {
        IRON_ERROR_EXEC("Instance field %s is outside the stack slot it is accessed through", field->name ? field->name : "<unknown field>");
        return IRON_FALSE;
    }

    iron_sb_init(&names, NULL, 128);
    append_diagnostic_type_name(&names, iron_gc_get_type(owner));
    iron_sb_append_cstr(&names, " field=");
    append_diagnostic_type_name(&names, field->declaring_type);
    IRON_ERROR_EXEC("Instance field storage is outside the object: runtime=%s::%s offset=%u field_size=%zu object_size=%zu",
                    names.data ? names.data : "", field->name ? field->name : "<unknown field>", field->offset, field_size, iron_gc_get_size(owner));
    iron_sb_destroy(&names);
    return IRON_FALSE;
}

static void read_storage_element(iron_stack_value_t *result, const void *address, iron_element_type_t element_type)
{
    memset(result, 0, sizeof(*result));

    switch (element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_U1: {
            iron_u8 value;

            memcpy(&value, address, sizeof(value));
            result->type = IRON_VAL_I32;
            result->value.i32 = (iron_i32)value;
            break;
        }
        case IRON_TYPE_I1: {
            iron_i8 value;

            memcpy(&value, address, sizeof(value));
            result->type = IRON_VAL_I32;
            result->value.i32 = (iron_i32)value;
            break;
        }
        case IRON_TYPE_CHAR:
        case IRON_TYPE_U2: {
            iron_u16 value;

            memcpy(&value, address, sizeof(value));
            result->type = IRON_VAL_I32;
            result->value.i32 = (iron_i32)value;
            break;
        }
        case IRON_TYPE_I2: {
            iron_i16 value;

            memcpy(&value, address, sizeof(value));
            result->type = IRON_VAL_I32;
            result->value.i32 = (iron_i32)value;
            break;
        }
        case IRON_TYPE_I4:
        case IRON_TYPE_U4: {
            result->type = IRON_VAL_I32;
            memcpy(&result->value.i32, address, sizeof(result->value.i32));
            break;
        }
        case IRON_TYPE_I8:
        case IRON_TYPE_U8: {
            result->type = IRON_VAL_I64;
            memcpy(&result->value.i64, address, sizeof(result->value.i64));
            break;
        }
        case IRON_TYPE_R4: {
            result->type = IRON_VAL_F32;
            memcpy(&result->value.f32, address, sizeof(result->value.f32));
            break;
        }
        case IRON_TYPE_R8: {
            result->type = IRON_VAL_F64;
            memcpy(&result->value.f64, address, sizeof(result->value.f64));
            break;
        }
        case IRON_TYPE_I:
        case IRON_TYPE_U:
        case IRON_TYPE_PTR:
        case IRON_TYPE_FNPTR: {
            result->type = IRON_VAL_PTR;
            memcpy(&result->value.ptr, address, sizeof(result->value.ptr));
            break;
        }
        default: {
            result->type = IRON_VAL_OBJ;
            memcpy(&result->value.obj, address, sizeof(result->value.obj));
            break;
        }
    }
}

static void push_field_value(iron_eval_stack_t *stack, const void *address, iron_element_type_t element_type)
{
    iron_stack_value_t value;

    read_storage_element(&value, address, element_type);
    iron_stack_push(stack, value);
}

static void *stack_value_address(const iron_stack_value_t *value)
{
    if (!value) {
        return NULL;
    }
    if (value->type == IRON_VAL_BYREF) {
        return value->value.byref.ptr;
    }
    if (value->type == IRON_VAL_I32) {
        return (void *)(uintptr_t)(iron_u32)value->value.i32;
    }
    if (value->type == IRON_VAL_I64) {
        return (void *)(uintptr_t)(iron_u64)value->value.i64;
    }

    return value->value.ptr;
}

static iron_stack_value_t *stack_value_addressed_slot(const iron_stack_value_t *value)
{
    if (!value || value->type != IRON_VAL_BYREF) {
        return NULL;
    }

    return (iron_stack_value_t *)value->value.byref.stack_slot;
}

static iron_value_type_t stack_value_type_for_element(iron_element_type_t element_type)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_CHAR:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2:
        case IRON_TYPE_I4:
        case IRON_TYPE_U4:
            return IRON_VAL_I32;
        case IRON_TYPE_I8:
        case IRON_TYPE_U8:
            return IRON_VAL_I64;
        case IRON_TYPE_R4:
            return IRON_VAL_F32;
        case IRON_TYPE_R8:
            return IRON_VAL_F64;
        case IRON_TYPE_I:
        case IRON_TYPE_U:
        case IRON_TYPE_PTR:
        case IRON_TYPE_FNPTR:
            return IRON_VAL_PTR;
        case IRON_TYPE_BYREF:
            return IRON_VAL_BYREF;
        case IRON_TYPE_VALUETYPE:
            return IRON_VAL_VALUETYPE;
        default:
            return IRON_VAL_OBJ;
    }
}

iron_runtime_type_t *iron_managed_reference_get_type(iron_domain_t *domain, void *object)
{
    if (!object) {
        return NULL;
    }
    if (domain && iron_domain_is_type_descriptor(domain, object)) {
        return iron_domain_well_known_type(domain, IRON_WELL_KNOWN_TYPE);
    }

    return iron_gc_get_type(object);
}

iron_bool iron_managed_reference_is_assignable(iron_domain_t *domain, void *object, iron_runtime_type_t *target_type)
{
    iron_runtime_type_t *object_type;

    if (!object) {
        return IRON_TRUE;
    }
    if (!target_type) {
        return IRON_FALSE;
    }

    object_type = iron_managed_reference_get_type(domain, object);
    if (object_type && iron_type_is_assignable_to(object_type, target_type)) {
        return IRON_TRUE;
    }

    /* System.Array.GetEnumerator is the storage-efficient non-generic enumerator used by the CoreLib Array base class. When an SZ array is consumed
     * through IEnumerable<T>, the VM adapts its boxed Current value to T. Preserve type safety here by accepting the adapter only when its backing
     * array element is compatible with the requested IEnumerator<T>. */
    if (iron_type_is_well_known(object_type, IRON_WELL_KNOWN_ARRAY_ENUMERATOR) &&
        iron_type_is_well_known(target_type->generic_definition, IRON_WELL_KNOWN_IENUMERATOR_T) &&
        target_type->generic_arg_count == 1 && target_type->generic_args && target_type->generic_args[0]) {
        iron_runtime_type_t *current_type;

        for (current_type = object_type; current_type; current_type = current_type->base_type) {
            iron_u32 field_index;

            for (field_index = 0; field_index < current_type->field_count; field_index++) {
                iron_runtime_field_t *field;

                field = current_type->fields[field_index];
                if (field && field->name && strcmp(field->name, "_array") == 0 &&
                    (iron_size)field->offset <= iron_gc_get_size(object) && sizeof(void *) <= iron_gc_get_size(object) - field->offset) {
                    void *array_object;
                    iron_runtime_type_t *array_type;
                    iron_runtime_type_t *requested_element;

                    memcpy(&array_object, (iron_u8 *)object + field->offset, sizeof(array_object));
                    array_type = iron_managed_reference_get_type(domain, array_object);
                    requested_element = target_type->generic_args[0];
                    if (!array_type || array_type->kind != IRON_KIND_ARRAY || !array_type->element) {
                        return IRON_FALSE;
                    }
                    if (array_type->element == requested_element) {
                        return IRON_TRUE;
                    }

                    return iron_type_is_managed_reference(array_type->element) && iron_type_is_managed_reference(requested_element) &&
                           iron_type_is_assignable_to(array_type->element, requested_element);
                }
            }
        }
    }

    return IRON_FALSE;
}

static void store_stack_slot_element(iron_stack_value_t *slot, iron_element_type_t element_type, const iron_stack_value_t *value)
{
    iron_value_type_t value_type;

    if (!slot || !value) {
        return;
    }

    value_type = stack_value_type_for_element(element_type);
    memset(&slot->value, 0, sizeof(slot->value));
    slot->type = value_type;

    switch (value_type) {
        case IRON_VAL_I32:
            slot->value.i32 = small_primitive_value(value->value.i32, element_type);
            break;
        case IRON_VAL_I64:
            slot->value.i64 = value->type == IRON_VAL_I32 ? (iron_i64)value->value.i32 : value->value.i64;
            break;
        case IRON_VAL_F32:
            slot->value.f32 = value->type == IRON_VAL_F64 ? (iron_f32)value->value.f64 : value->value.f32;
            break;
        case IRON_VAL_F64:
            slot->value.f64 = value->type == IRON_VAL_F32 ? (iron_f64)value->value.f32 : value->value.f64;
            break;
        case IRON_VAL_PTR:
            slot->value.ptr = value->value.ptr;
            break;
        case IRON_VAL_BYREF:
            slot->value.byref = value->value.byref;
            break;
        default:
            slot->value.obj = value->value.obj;
            break;
    }
}

static void store_field_value(void *object, void *address, iron_element_type_t element_type, const iron_stack_value_t *value)
{
    switch (element_type) {
        case IRON_TYPE_BOOLEAN:
        case IRON_TYPE_I1:
        case IRON_TYPE_U1: {
            iron_u8 converted = (iron_u8)value->value.i32;
            memcpy(address, &converted, sizeof(converted));
            break;
        }
        case IRON_TYPE_CHAR:
        case IRON_TYPE_I2:
        case IRON_TYPE_U2: {
            iron_u16 converted = (iron_u16)value->value.i32;
            memcpy(address, &converted, sizeof(converted));
            break;
        }
        case IRON_TYPE_I4:
        case IRON_TYPE_U4:
            memcpy(address, &value->value.i32, sizeof(value->value.i32));
            break;
        case IRON_TYPE_I8:
        case IRON_TYPE_U8: {
            iron_i64 converted = value->type == IRON_VAL_I32 ? (iron_i64)value->value.i32 : value->value.i64;
            memcpy(address, &converted, sizeof(converted));
            break;
        }
        case IRON_TYPE_R4: {
            iron_f32 converted = value->type == IRON_VAL_F64 ? (iron_f32)value->value.f64 : value->value.f32;
            memcpy(address, &converted, sizeof(converted));
            break;
        }
        case IRON_TYPE_R8: {
            iron_f64 converted = value->type == IRON_VAL_F32 ? (iron_f64)value->value.f32 : value->value.f64;
            memcpy(address, &converted, sizeof(converted));
            break;
        }
        case IRON_TYPE_I:
        case IRON_TYPE_U:
        case IRON_TYPE_PTR:
        case IRON_TYPE_FNPTR:
            memcpy(address, &value->value.ptr, sizeof(value->value.ptr));
            break;
        default:
            iron_gc_write_barrier(object, (void **)address, value->value.obj);
            break;
    }
}

static iron_bool push_storage_value(iron_exec_context_t *ctx,
                                    iron_eval_stack_t *stack,
                                    const void *storage,
                                    iron_runtime_type_t *type)
{
    if (!ctx || !stack || !storage || !type) {
        return IRON_FALSE;
    }

    if (iron_type_is_managed_reference(type)) {
        void *object;

        memcpy(&object, storage, sizeof(object));
        iron_stack_push_obj(stack, object);
        return IRON_TRUE;
    }

    if (type->element_type != IRON_TYPE_END && type->element_type != IRON_TYPE_VALUETYPE) {
        push_field_value(stack, storage, type->element_type);
        return IRON_TRUE;
    }

    {
        void *value_copy;
        iron_size storage_size;

        storage_size = iron_type_storage_size(type);
        /* The owner of storage may already be off the evaluation stack (ldfld, ldelem, ldobj popped it). */
        value_copy = iron_gc_alloc_copy(&ctx->gc, type, storage_size, storage);
        if (!value_copy) {
            return IRON_FALSE;
        }
        {
            iron_stack_value_t value;

            memset(&value, 0, sizeof(value));
            value.type = IRON_VAL_VALUETYPE;
            value.value.obj = value_copy;
            iron_stack_push(stack, value);
        }
    }

    return IRON_TRUE;
}

static iron_bool store_storage_value(void *owner,
                                     void *storage,
                                     iron_runtime_type_t *type,
                                     const iron_stack_value_t *value)
{
    if (!storage || !type || !value) {
        return IRON_FALSE;
    }

    if (iron_type_is_managed_reference(type)) {
        void *object;

        object = value->value.obj;
        if (value->type != IRON_VAL_OBJ || !iron_managed_reference_is_assignable(type->module && type->module->assembly ? type->module->assembly->domain : NULL, object, type)) {
            return IRON_FALSE;
        }
        iron_gc_write_barrier(owner, (void **)storage, object);
        return IRON_TRUE;
    }

    if (type->element_type != IRON_TYPE_END && type->element_type != IRON_TYPE_VALUETYPE) {
        if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && value->value.obj) {
            iron_runtime_type_t *value_type;
            iron_size storage_size;

            value_type = iron_gc_get_type(value->value.obj);
            storage_size = iron_type_storage_size(type);
            if (value_type != type || storage_size > value_type->instance_size) {
                return IRON_FALSE;
            }

            memcpy(storage, value->value.obj, storage_size);
            return IRON_TRUE;
        }
        if (value->type == IRON_VAL_BYREF && value->value.byref.ptr) {
            memcpy(storage, value->value.byref.ptr, iron_type_storage_size(type));
            return IRON_TRUE;
        }

        store_field_value(owner, storage, type->element_type, value);
        return IRON_TRUE;
    }

    {
        const void *source;
        iron_size storage_size;

        storage_size = iron_type_storage_size(type);
        if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && !value->value.obj) {
            source = NULL;
        } else if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && value->value.obj && iron_gc_get_type(value->value.obj) == type) {
            source = value->value.obj;
        } else if (value->type == IRON_VAL_PTR || value->type == IRON_VAL_BYREF) {
            source = stack_value_address(value);
        } else if (storage_size <= sizeof(value->value)) {
            source = &value->value;
        } else {
            return IRON_FALSE;
        }

        if (!source) {
            return IRON_FALSE;
        }
        memcpy(storage, source, storage_size);
    }

    return IRON_TRUE;
}

iron_bool iron_stack_value_load_from_storage(iron_exec_context_t *ctx,
                                             iron_stack_value_t *result,
                                             const void *storage,
                                             iron_runtime_type_t *type)
{
    if (!ctx || !result || !storage || !type) {
        return IRON_FALSE;
    }

    if (iron_type_is_managed_reference(type)) {
        memset(result, 0, sizeof(*result));
        result->type = IRON_VAL_OBJ;
        memcpy(&result->value.obj, storage, sizeof(result->value.obj));
        return IRON_TRUE;
    }

    if (type->element_type != IRON_TYPE_END && type->element_type != IRON_TYPE_VALUETYPE) {
        read_storage_element(result, storage, type->element_type);
        return IRON_TRUE;
    }

    result->value.obj = iron_gc_box(ctx, type, storage);
    if (!result->value.obj) {
        return IRON_FALSE;
    }
    result->type = IRON_VAL_VALUETYPE;
    return IRON_TRUE;
}

iron_bool iron_stack_value_store_to_storage(void *owner,
                                            void *storage,
                                            iron_runtime_type_t *type,
                                            const iron_stack_value_t *value)
{
    return store_storage_value(owner, storage, type, value);
}

static iron_result_t get_array_intrinsic_storage(iron_stack_value_t *args,
                                                 iron_u32 arg_count,
                                                 void **array,
                                                 iron_runtime_type_t **element_type,
                                                 void **storage)
{
    iron_i32 indices[IRON_ARRAY_MAX_RANK];
    iron_u32 rank;
    iron_u32 dimension;
    iron_size offset;

    if (!args || arg_count < 2 || !array || !element_type || !storage) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array intrinsic arguments");
    }

    *array = args[0].value.obj;
    if (!*array) {
        return IRON_ERROR(IRON_ERR_NULL_REFERENCE, "NullReferenceException");
    }

    rank = iron_array_get_rank(*array);
    if (rank == 0 || rank > IRON_ARRAY_MAX_RANK || arg_count != rank + 1U) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array intrinsic index count does not match the array rank");
    }

    for (dimension = 0; dimension < rank; dimension++) {
        if (args[dimension + 1U].type != IRON_VAL_I32) {
            return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Array indices must be Int32 values");
        }
        indices[dimension] = args[dimension + 1U].value.i32;
    }

    if (!iron_array_get_element_offset(*array, indices, rank, &offset)) {
        return IRON_ERROR(IRON_ERR_INDEX_OUT_OF_RANGE, "IndexOutOfRangeException");
    }

    *element_type = iron_array_get_element_type(*array);
    if (!*element_type) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Array has no element type");
    }

    *storage = (iron_u8 *)iron_array_get_data(*array) + offset;
    return IRON_SUCCESS;
}

static iron_result_t invoke_array_get(iron_exec_context_t *ctx,
                                      iron_stack_value_t *args,
                                      iron_u32 arg_count,
                                      iron_stack_value_t *result)
{
    void *array;
    void *storage = NULL;
    iron_runtime_type_t *element_type;
    iron_result_t resolution;

    if (!ctx || !result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array Get invocation");
    }

    resolution = get_array_intrinsic_storage(args, arg_count, &array, &element_type, &storage);
    if (!IRON_RESULT_OK(resolution)) {
        return resolution;
    }
    (void)array;

    if (!iron_stack_value_load_from_storage(ctx, result, storage, element_type)) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to load a multidimensional array element");
    }
    return IRON_SUCCESS;
}

static iron_result_t invoke_array_set(iron_exec_context_t *ctx,
                                      iron_stack_value_t *args,
                                      iron_u32 arg_count,
                                      iron_stack_value_t *result)
{
    void *array;
    void *storage = NULL;
    iron_runtime_type_t *element_type;
    iron_result_t resolution;

    if (!args || arg_count < 3) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array Set invocation");
    }

    resolution = get_array_intrinsic_storage(args, arg_count - 1U, &array, &element_type, &storage);
    if (!IRON_RESULT_OK(resolution)) {
        return resolution;
    }

    if (!iron_stack_value_store_to_storage(array, storage, element_type, &args[arg_count - 1U])) {
        /* As stelem.ref (III.4.27): a reference the element type does not accept raises ArrayTypeMismatchException. */
        if (iron_type_is_managed_reference(element_type) && args[arg_count - 1U].type == IRON_VAL_OBJ &&
            iron_throw_new(iron_exec_get_current_thread(ctx), "System.ArrayTypeMismatchException",
                           "Attempted to access an element as a type incompatible with the array.")) {
            return IRON_ERROR(IRON_ERR_EXCEPTION, "ArrayTypeMismatchException");
        }
        return IRON_ERROR(IRON_ERR_INVALID_CAST, "Array element store failed");
    }

    if (result) {
        result->type = IRON_VAL_VOID;
    }
    return IRON_SUCCESS;
}

static iron_result_t invoke_array_address(iron_exec_context_t *ctx,
                                          iron_stack_value_t *args,
                                          iron_u32 arg_count,
                                          iron_stack_value_t *result)
{
    void *array;
    void *storage = NULL;
    iron_runtime_type_t *element_type;
    iron_result_t resolution;

    (void)ctx;
    if (!result) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid array Address invocation");
    }

    resolution = get_array_intrinsic_storage(args, arg_count, &array, &element_type, &storage);
    if (!IRON_RESULT_OK(resolution)) {
        return resolution;
    }
    (void)array;
    (void)element_type;

    memset(result, 0, sizeof(*result));
    result->type = IRON_VAL_PTR;
    result->value.ptr = storage;
    return IRON_SUCCESS;
}

static iron_result_t invoke_array_constructor(iron_exec_context_t *ctx,
                                              iron_stack_value_t *args,
                                              iron_u32 arg_count,
                                              iron_stack_value_t *result)
{
    (void)ctx;

    if (!args || arg_count < 2 || !args[0].value.obj) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid multidimensional array constructor invocation");
    }

    if (result) {
        result->type = IRON_VAL_VOID;
    }
    return IRON_SUCCESS;
}

iron_bool iron_box_storage_value(iron_exec_context_t *ctx, iron_runtime_type_t *type, const void *storage, void **result)
{
    iron_runtime_type_t *argument;

    if (!ctx || !type || !storage || !result) {
        return IRON_FALSE;
    }

    argument = iron_type_nullable_argument(type);
    if (argument) {
        iron_u32 has_value_offset;
        iron_u32 value_offset;

        if (!iron_type_nullable_layout(type, &has_value_offset, &value_offset)) {
            return IRON_FALSE;
        }
        if (*((const iron_u8 *)storage + has_value_offset) == 0) {
            *result = NULL;
            return IRON_TRUE;
        }

        type = argument;
        storage = (const iron_u8 *)storage + value_offset;
    }

    *result = iron_gc_box(ctx, type, storage);
    return *result != NULL;
}

iron_bool iron_stack_value_box(iron_exec_context_t *ctx, iron_runtime_type_t *type, const iron_stack_value_t *value, void **result)
{
    iron_thread_context_t *thread;
    iron_u32 stack_base;
    iron_bool success;

    if (!ctx || !type || !value || !result || type->element_type == IRON_TYPE_VOID) {
        return IRON_FALSE;
    }
    if (iron_type_is_managed_reference(type)) {
        *result = value->value.obj;
        return value->type == IRON_VAL_OBJ && iron_managed_reference_is_assignable(ctx->domain, *result, type);
    }

    thread = iron_exec_get_current_thread(ctx);
    if (!thread) {
        return IRON_FALSE;
    }

    /* Keep struct storage and interior references alive across the boxing allocation. */
    stack_base = thread->eval_stack.size;
    iron_stack_push(&thread->eval_stack, *value);
    /* An IRON_VAL_PTR of a primitive type (IntPtr, UIntPtr, an enum over them) is the number itself, not the address of
     * its storage. */
    if (value->type == IRON_VAL_VALUETYPE || value->type == IRON_VAL_OBJ || value->type == IRON_VAL_BYREF ||
        (value->type == IRON_VAL_PTR && (type->element_type == IRON_TYPE_END || type->element_type == IRON_TYPE_VALUETYPE))) {
        const void *storage;

        storage = value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE ? value->value.obj : stack_value_address(value);
        success = iron_box_storage_value(ctx, type, storage, result);
    } else {
        *result = iron_gc_alloc_object(&ctx->gc, type, iron_type_storage_size(type));
        success = *result && store_storage_value(*result, *result, type, value);
    }

    thread->eval_stack.size = stack_base;
    return success;
}

iron_result_t iron_nullable_unbox(iron_exec_context_t *ctx, iron_runtime_type_t *type, void *object, iron_stack_value_t *result)
{
    iron_runtime_type_t *argument;
    iron_thread_context_t *thread;
    iron_u32 has_value_offset;
    iron_u32 value_offset;
    void *storage;

    argument = iron_type_nullable_argument(type);
    if (!argument || !result || !iron_type_nullable_layout(type, &has_value_offset, &value_offset)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid nullable type layout");
    }
    if (object && iron_managed_reference_get_type(ctx->domain, object) != argument) {
        return IRON_ERROR(IRON_ERR_INVALID_CAST, "Boxed value does not match the nullable argument");
    }

    thread = iron_exec_get_current_thread(ctx);
    if (!thread) {
        return IRON_ERROR(IRON_ERR_INVALID_STATE, "Nullable unboxing requires a managed thread");
    }

    iron_stack_push_obj(&thread->eval_stack, object);
    storage = iron_gc_alloc_object(&ctx->gc, type, type->instance_size);
    iron_stack_pop(&thread->eval_stack);
    if (!storage) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate nullable value storage");
    }

    memset(storage, 0, type->instance_size);
    if (object) {
        *((iron_u8 *)storage + has_value_offset) = 1;
        memcpy((iron_u8 *)storage + value_offset, object, iron_type_storage_size(argument));
    }

    memset(result, 0, sizeof(*result));
    result->type = IRON_VAL_VALUETYPE;
    result->value.obj = storage;
    return IRON_SUCCESS;
}

static iron_bool store_stack_slot_value(iron_exec_context_t *ctx,
                                        iron_stack_value_t *slot,
                                        iron_runtime_type_t *type,
                                        const iron_stack_value_t *value)
{
    if (!ctx || !slot || !type || !value) {
        return IRON_FALSE;
    }

    if (iron_type_is_managed_reference(type)) {
        if (value->type != IRON_VAL_OBJ || !iron_managed_reference_is_assignable(ctx->domain, value->value.obj, type)) {
            return IRON_FALSE;
        }
        memset(&slot->value, 0, sizeof(slot->value));
        slot->type = IRON_VAL_OBJ;
        slot->value.obj = value->value.obj;
        return IRON_TRUE;
    }

    if (type->element_type != IRON_TYPE_END && type->element_type != IRON_TYPE_VALUETYPE) {
        if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && value->value.obj) {
            iron_runtime_type_t *value_type;
            iron_stack_value_t direct_value;

            value_type = iron_gc_get_type(value->value.obj);
            if (value_type != type) {
                return IRON_FALSE;
            }

            read_storage_element(&direct_value, value->value.obj, type->element_type);
            store_stack_slot_element(slot, type->element_type, &direct_value);
            return IRON_TRUE;
        }
        if (value->type == IRON_VAL_BYREF && value->value.byref.ptr) {
            iron_stack_value_t direct_value;

            read_storage_element(&direct_value, value->value.byref.ptr, type->element_type);
            store_stack_slot_element(slot, type->element_type, &direct_value);
            return IRON_TRUE;
        }

        store_stack_slot_element(slot, type->element_type, value);
        return IRON_TRUE;
    }

    {
        const void *source;
        void *value_copy;
        iron_size storage_size;

        storage_size = iron_type_storage_size(type);
        if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && !value->value.obj) {
            source = NULL;
        } else if ((value->type == IRON_VAL_OBJ || value->type == IRON_VAL_VALUETYPE) && value->value.obj && iron_gc_get_type(value->value.obj) == type) {
            source = value->value.obj;
        } else if (value->type == IRON_VAL_PTR || value->type == IRON_VAL_BYREF) {
            source = stack_value_address(value);
        } else if (storage_size <= sizeof(value->value)) {
            source = &value->value;
        } else {
            return IRON_FALSE;
        }

        value_copy = slot->type == IRON_VAL_VALUETYPE && slot->value.obj && iron_gc_get_type(slot->value.obj) == type ? slot->value.obj : NULL;
        if (value_copy) {
            if (source) {
                memmove(value_copy, source, storage_size);
            } else {
                memset(value_copy, 0, storage_size);
            }
        } else {
            /* The source may be a value already popped from the evaluation stack (stloc, starg). */
            value_copy = iron_gc_alloc_copy(&ctx->gc, type, storage_size, source);
        }
        if (!value_copy) {
            return IRON_FALSE;
        }
        memset(&slot->value, 0, sizeof(slot->value));
        slot->type = IRON_VAL_VALUETYPE;
        slot->value.obj = value_copy;
    }

    return IRON_TRUE;
}

static iron_bool push_stack_value_copy(iron_exec_context_t *ctx, iron_eval_stack_t *stack, const iron_stack_value_t *value)
{
    iron_stack_value_t copy;

    if (value->type != IRON_VAL_VALUETYPE || !value->value.obj) {
        iron_stack_push(stack, *value);
        return IRON_TRUE;
    }

    memset(&copy, 0, sizeof(copy));
    if (!store_stack_slot_value(ctx, &copy, iron_gc_get_type(value->value.obj), value)) {
        return IRON_FALSE;
    }

    iron_stack_push(stack, copy);
    return IRON_TRUE;
}

/* The declared type of argument or local index of frame, NULL when unknown. */
static const iron_runtime_type_t *variable_type(const iron_stack_frame_t *frame, iron_bool argument, iron_u32 index)
{
    if (!frame->method) {
        return NULL;
    }
    if (argument) {
        /* A vararg call's extra arguments (II.15.3) have no declared parameter. */
        iron_u32 declared = frame->method->param_count + ((frame->method->attrs & IRON_METHOD_STATIC) == 0 ? 1u : 0u);

        return index < declared ? iron_ir_argument_type(frame->method, index) : NULL;
    }
    return frame->method->locals ? frame->method->locals[index] : NULL;
}

/* A load of a slot narrower than int32 in a frame that has handed out a pointer to such a slot: the value is taken
 * from the low-order bytes of its int32 (small_primitive_value), which a write through the pointer may have changed
 * alone. */
static void push_narrow_variable_value(iron_eval_stack_t *stack, const iron_stack_frame_t *frame, iron_bool argument, iron_u32 index,
                                       const iron_stack_value_t *slot)
{
    const iron_runtime_type_t *declared = variable_type(frame, argument, index);
    iron_stack_value_t value = *slot;

    if (declared) {
        value.value.i32 = small_primitive_value(slot->value.i32, declared->element_type);
    }
    iron_stack_push(stack, value);
}

/* ldarg and ldloc (III.3.38, III.3.43): pushes a copy of argument or local index. Until the frame hands out a pointer
 * to a slot narrower than int32 (IRON_FRAME_NARROW_ADDRESSED), every store to such a slot goes through its whole
 * int32, so the copy needs no extension. */
static inline iron_bool push_variable_value(iron_exec_context_t *ctx, iron_eval_stack_t *stack, const iron_stack_frame_t *frame, iron_bool argument,
                                            iron_u32 index)
{
    const iron_stack_value_t *slot = argument ? &frame->args[index] : &frame->locals[index];

    if ((frame->flags & IRON_FRAME_NARROW_ADDRESSED) != 0 && slot->type == IRON_VAL_I32) {
        push_narrow_variable_value(stack, frame, argument, index, slot);
        return IRON_TRUE;
    }
    return push_stack_value_copy(ctx, stack, slot);
}

static iron_bool store_variable_value(iron_exec_context_t *ctx, iron_stack_value_t *slot, const iron_stack_value_t *value)
{
    if (value->type == IRON_VAL_TYPEDREF) {
        /* A CLI typed reference is the address/type pair itself, not a boxed struct. */
        *slot = *value;
        return IRON_TRUE;
    }

    if (slot->type == IRON_VAL_VALUETYPE && slot->value.obj) {
        /* Keep a local/argument's storage stable while managed byrefs point into it. */
        return store_storage_value(NULL, slot->value.obj, iron_gc_get_type(slot->value.obj), value);
    }

    if (value->type == IRON_VAL_VALUETYPE && value->value.obj) {
        return store_stack_slot_value(ctx, slot, iron_gc_get_type(value->value.obj), value);
    }

    *slot = *value;
    return IRON_TRUE;
}

iron_bool iron_stack_value_init_default(iron_exec_context_t *ctx, iron_stack_value_t *value, iron_runtime_type_t *type)
{
    iron_stack_value_t zero_value;

    if (!ctx || !value || !type) {
        return IRON_FALSE;
    }

    memset(&zero_value, 0, sizeof(zero_value));
    if (type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM) {
        zero_value.type = IRON_VAL_VALUETYPE;
    } else {
        zero_value.type = stack_value_type_for_element(type->element_type);
    }
    return store_stack_slot_value(ctx, value, type, &zero_value);
}

static iron_bool push_address_value(iron_exec_context_t *ctx,
                                    iron_eval_stack_t *stack,
                                    const iron_stack_value_t *address_value,
                                    iron_runtime_type_t *type)
{
    iron_stack_value_t *slot;

    slot = stack_value_addressed_slot(address_value);
    if (!slot) {
        return push_storage_value(ctx, stack, stack_value_address(address_value), type);
    }

    if (!iron_type_is_managed_reference(type) && type->element_type == IRON_TYPE_END &&
        (type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM)) {
        iron_stack_value_t copy;

        memset(&copy, 0, sizeof(copy));
        if (!store_stack_slot_value(ctx, &copy, type, slot)) {
            return IRON_FALSE;
        }
        iron_stack_push(stack, copy);
    } else if (slot->type == IRON_VAL_I32 && type->element_type != IRON_TYPE_END && iron_type_storage_size(type) < sizeof(iron_i32)) {
        /* A read narrower than the int32 slot reads the bytes at the pointer, as memory does: the low-order bytes for a
         * narrow local (iron_stack_push_slot_byref), the leading bytes of an int32 on a big-endian host. */
        push_field_value(stack, stack_value_address(address_value), type->element_type);
    } else {
        iron_stack_push(stack, *slot);
    }

    return IRON_TRUE;
}

static iron_bool store_address_value(iron_exec_context_t *ctx,
                                     const iron_stack_value_t *address_value,
                                     iron_runtime_type_t *type,
                                     const iron_stack_value_t *value)
{
    iron_stack_value_t *slot;

    slot = stack_value_addressed_slot(address_value);
    if (slot) {
        return store_stack_slot_value(ctx, slot, type, value);
    }

    return store_storage_value(NULL, stack_value_address(address_value), type, value);
}

/* The generic context of the thread's current frame: the type arguments of its method's declaring type and of the
 * method itself (VAR and MVAR, II.23.2.12). */
static void frame_generic_context(const iron_thread_context_t *thread, iron_runtime_type_t ***type_arguments, iron_u32 *type_argument_count,
                                  iron_runtime_type_t ***method_arguments, iron_u32 *method_argument_count)
{
    const iron_runtime_method_t *method = thread && thread->current_frame ? thread->current_frame->method : NULL;
    const iron_runtime_type_t *declaring = method ? method->declaring_type : NULL;

    *type_arguments = declaring ? declaring->generic_args : NULL;
    *type_argument_count = declaring ? declaring->generic_arg_count : 0;
    *method_arguments = method ? method->generic_args : NULL;
    *method_argument_count = method ? method->generic_arg_count : 0;
}

static iron_runtime_type_t *resolve_type_signature(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_sig_reader_t *reader)
{
    iron_runtime_type_t **type_arguments;
    iron_runtime_type_t **method_arguments;
    iron_u32 type_argument_count;
    iron_u32 method_argument_count;

    frame_generic_context(thread, &type_arguments, &type_argument_count, &method_arguments, &method_argument_count);
    return iron_signature_resolve_type(assembly, reader, type_arguments, type_argument_count, method_arguments, method_argument_count, NULL, NULL);
}

static iron_runtime_type_t *resolve_type_spec(iron_thread_context_t *thread, iron_assembly_t *assembly, iron_token_t token)
{
    iron_runtime_type_t **type_arguments;
    iron_runtime_type_t **method_arguments;
    iron_u32 type_argument_count;
    iron_u32 method_argument_count;

    frame_generic_context(thread, &type_arguments, &type_argument_count, &method_arguments, &method_argument_count);
    return iron_type_spec_resolve_in_context(assembly, token, type_arguments, type_argument_count, method_arguments, method_argument_count);
}

static iron_runtime_type_t *resolve_runtime_type_token_uncached(iron_thread_context_t *thread, iron_token_t token)
{
    iron_assembly_t *assembly;

    if (!thread || !thread->current_frame) {
        return NULL;
    }

    assembly = get_frame_assembly(thread->current_frame);
    if (!assembly) {
        return NULL;
    }
    if (IRON_TOKEN_TABLE(token) == IRON_TABLE_TYPE_SPEC) {
        return resolve_type_spec(thread, assembly, token);
    }
    return iron_type_resolve_token(assembly->module, token);
}

/* resolve_runtime_type_token_uncached, cached per calling method (token_cache.h). */
static iron_runtime_type_t *resolve_runtime_type_token(iron_thread_context_t *thread, iron_token_t token)
{
    iron_runtime_method_t *caller = thread && thread->current_frame ? thread->current_frame->method : NULL;
    const iron_token_cache_entry_t *entry = caller ? iron_token_cache_find(caller->token_cache, token, IRON_TOKEN_CACHE_TYPE) : NULL;
    iron_runtime_type_t *type;

    if (entry) {
        return (iron_runtime_type_t *)entry->value;
    }
    type = resolve_runtime_type_token_uncached(thread, token);
    if (caller) {
        iron_token_cache_store(&caller->token_cache, token, IRON_TOKEN_CACHE_TYPE, type, NULL);
    }
    return type;
}

/* Whether a box of type boxed unboxes as type target: the same type, or an enum and its underlying primitive type, or
 * two enums with the same underlying type (I.8.7: an enum's underlying type is its reduced type; measured on .NET,
 * which accepts exactly these and rejects a change of size or signedness, int to uint included). The loader stores an
 * enum's underlying type as its element type, as it does for the primitive types themselves. */
iron_bool iron_exec_unbox_compatible(iron_runtime_type_t *boxed, iron_runtime_type_t *target)
{
    if (!boxed || !target) {
        return IRON_FALSE;
    }
    if (boxed == target || iron_type_is_assignable_to(boxed, target)) {
        return IRON_TRUE;
    }
    if (boxed->kind != IRON_KIND_ENUM && target->kind != IRON_KIND_ENUM) {
        return IRON_FALSE;
    }
    switch (boxed->element_type) {
        case IRON_TYPE_BOOLEAN: case IRON_TYPE_CHAR: case IRON_TYPE_I1: case IRON_TYPE_U1: case IRON_TYPE_I2:
        case IRON_TYPE_U2: case IRON_TYPE_I4: case IRON_TYPE_U4: case IRON_TYPE_I8: case IRON_TYPE_U8: case IRON_TYPE_I:
        case IRON_TYPE_U:
            /* A type with a primitive element type is that primitive or an enum over it. */
            return boxed->element_type == target->element_type;
        default:
            return IRON_FALSE;
    }
}

static iron_bool checked_instruction_target(iron_u32 base, iron_i32 displacement, iron_u32 code_size, iron_u32 *target)
{
    iron_i64 calculated;

    calculated = (iron_i64)base + (iron_i64)displacement;
    if (calculated < 0 || calculated >= (iron_i64)code_size) {
        return IRON_FALSE;
    }

    *target = (iron_u32)calculated;
    return IRON_TRUE;
}

static iron_bool stack_value_to_native_size(const iron_stack_value_t *value, iron_size *size)
{
    iron_u64 converted;

    if (!value || !size) {
        return IRON_FALSE;
    }

    if (value->type == IRON_VAL_I32) {
        converted = (iron_u64)(iron_u32)value->value.i32;
    } else if (value->type == IRON_VAL_I64) {
        converted = (iron_u64)value->value.i64;
    } else if (value->type == IRON_VAL_PTR) {
        converted = (iron_u64)(iron_size)value->value.ptr;
    } else {
        return IRON_FALSE;
    }

    if (converted > (iron_u64)(iron_size)-1) {
        return IRON_FALSE;
    }

    *size = (iron_size)converted;
    return IRON_TRUE;
}

/* ============================================================================
 * IL Interpreter - Single Instruction Execution
 * ============================================================================ */

static iron_bool find_next_leave_finally(const iron_method_body_t *body,
                                         iron_u32 leave_offset,
                                         iron_u32 target_offset,
                                         iron_u32 completed_try_length,
                                         iron_u32 *handler_index)
{
    iron_u32 best_index;
    iron_u32 best_try_length;
    iron_u32 index;

    if (!body || !handler_index) {
        return IRON_FALSE;
    }

    best_index = UINT32_MAX;
    best_try_length = UINT32_MAX;
    for (index = 0; index < body->exception_count; index++) {
        const iron_exception_clause_t *clause;
        iron_u32 clause_kind;
        iron_u32 try_end;

        clause = &body->exceptions[index];
        clause_kind = clause->flags & (IRON_EX_CLAUSE_FILTER | IRON_EX_CLAUSE_FINALLY | IRON_EX_CLAUSE_FAULT);
        if (clause_kind != IRON_EX_CLAUSE_FINALLY || clause->try_length <= completed_try_length ||
            clause->try_length > UINT32_MAX - clause->try_offset) {
            continue;
        }

        try_end = clause->try_offset + clause->try_length;
        if (leave_offset >= clause->try_offset && leave_offset < try_end &&
            (target_offset < clause->try_offset || target_offset >= try_end) && clause->try_length < best_try_length) {
            best_index = index;
            best_try_length = clause->try_length;
        }
    }

    if (best_index == UINT32_MAX) {
        return IRON_FALSE;
    }

    *handler_index = best_index;
    return IRON_TRUE;
}

iron_bool iron_exec_enter_finally(iron_thread_context_t *thread, iron_u32 handler_index,
                                  iron_u32 leave_offset, iron_u32 leave_target, iron_exception_t *exception)
{
    iron_stack_frame_t *frame;
    iron_finally_continuation_t *continuation;

    frame = thread->current_frame;
    if (!frame->method || !frame->method->body || handler_index >= frame->method->body->exception_count) {
        return IRON_FALSE;
    }

    continuation = (iron_finally_continuation_t *)iron_alloc(thread->exec_ctx->allocator, sizeof(*continuation));
    if (!continuation) {
        return IRON_FALSE;
    }

    continuation->previous = frame->finally_continuation;
    continuation->exception = exception;
    continuation->handler_index = handler_index;
    continuation->leave_offset = leave_offset;
    continuation->leave_target = leave_target;
    frame->finally_continuation = continuation;
    frame->exception_handler_index = handler_index;
    frame->flags |= IRON_FRAME_FINALLY;
    frame->ip = frame->method->body->exceptions[handler_index].handler_offset;

    /* The suspended exception is rooted by the frame, not by mutable thread state.
     * Calls and nested catches inside this finally may throw and handle other exceptions. */
    thread->exception_state.current_exception = NULL;
    return IRON_TRUE;
}

void iron_exec_end_catches(iron_thread_context_t *thread, iron_u32 offset)
{
    iron_stack_frame_t *frame;

    frame = thread ? thread->current_frame : NULL;
    while (frame && frame->active_catch &&
           (offset < frame->active_catch->handler_offset || offset - frame->active_catch->handler_offset >= frame->active_catch->handler_length)) {
        iron_active_catch_t *ended;

        ended = frame->active_catch;
        frame->active_catch = ended->previous;
        iron_free(thread->exec_ctx->allocator, ended, sizeof(*ended));
    }
}

iron_bool iron_exec_enter_catch(iron_thread_context_t *thread, const iron_exception_clause_t *clause, iron_exception_t *exception)
{
    iron_active_catch_t *entered;

    if (!thread || !thread->current_frame || !clause) {
        return IRON_FALSE;
    }
    iron_exec_end_catches(thread, clause->handler_offset);
    entered = (iron_active_catch_t *)iron_alloc(thread->exec_ctx->allocator, sizeof(*entered));
    if (!entered) {
        return IRON_FALSE;
    }
    entered->previous = thread->current_frame->active_catch;
    entered->exception = exception;
    entered->handler_offset = clause->handler_offset;
    entered->handler_length = clause->handler_length;
    thread->current_frame->active_catch = entered;
    return IRON_TRUE;
}

void iron_exec_discard_finally(iron_thread_context_t *thread, iron_u32 target_offset)
{
    iron_stack_frame_t *frame;

    frame = thread->current_frame;
    while (frame->finally_continuation) {
        iron_finally_continuation_t *continuation;
        const iron_exception_clause_t *clause;

        continuation = frame->finally_continuation;
        clause = &frame->method->body->exceptions[continuation->handler_index];
        if (target_offset != UINT32_MAX && target_offset >= clause->handler_offset &&
            target_offset - clause->handler_offset < clause->handler_length) {
            break;
        }

        frame->finally_continuation = continuation->previous;
        iron_free(thread->exec_ctx->allocator, continuation, sizeof(*continuation));
    }

    if (!frame->finally_continuation) {
        frame->flags &= ~IRON_FRAME_FINALLY;
    }
}

iron_result_t iron_exec_load_literal(iron_thread_context_t *thread, iron_runtime_method_t *method, iron_token_t token, void **literal)
{
    iron_exec_context_t *exec_ctx = thread->exec_ctx;
    iron_assembly_t *assembly = NULL;
    const iron_u16 *str_data;
    iron_u32 str_len;
    void *str_obj;
    iron_u16 *destination;
    iron_u32 character_index;

    /* III.4.16: ldstr of equal character sequences yields the same object, so literals are interned; each method
     * caches its literals by token. */
    if (method) {
        const iron_token_cache_entry_t *cached = iron_token_cache_find(method->token_cache, token, IRON_TOKEN_CACHE_STRING);

        if (cached) {
            *literal = cached->value;
            return IRON_SUCCESS;
        }
    }
    if (method && method->declaring_type && method->declaring_type->module && method->declaring_type->module->assembly) {
        assembly = method->declaring_type->module->assembly;
    } else if (exec_ctx->domain && exec_ctx->domain->assembly_count > 0) {
        assembly = exec_ctx->domain->assemblies[exec_ctx->domain->assembly_count - 1];
    }
    if (!assembly || !IRON_RESULT_OK(iron_metadata_get_user_string(&assembly->metadata, token & 0x00FFFFFFu, &str_data, &str_len))) {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Common Language Runtime detected an invalid program.");
    }
    str_obj = iron_gc_alloc_string(exec_ctx, NULL, str_len);
    if (!str_obj) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Cannot allocate a string literal");
    }
    destination = (iron_u16 *)((iron_u8 *)str_obj + sizeof(iron_u32));
    for (character_index = 0; character_index < str_len; character_index++) {
        destination[character_index] = iron_read_u16_le((const iron_u8 *)str_data + (iron_size)character_index * sizeof(iron_u16));
    }
    str_obj = iron_exec_intern_string(exec_ctx, str_obj);
    if (method && iron_exec_find_interned_string(exec_ctx, str_obj) == str_obj) {
        iron_token_cache_store(&method->token_cache, token, IRON_TOKEN_CACHE_STRING, str_obj, NULL);
    }
    *literal = str_obj;
    return IRON_SUCCESS;
}

/* The storage of a static field for thread: its block of thread statics for a [ThreadStatic] field, the type's statics
 * (or its RVA data) otherwise; NULL when there is none (for a thread static, when its block cannot be allocated). */
static void *static_field_address(iron_thread_context_t *thread, iron_runtime_field_t *field)
{
    return iron_field_is_thread_static(field) ? iron_field_get_thread_static_address(field, thread) : iron_field_get_address(field, NULL);
}

iron_interp_result_t iron_exec_instructions(iron_thread_context_t *thread, iron_u32 budget)
{
    iron_stack_frame_t *frame;
    iron_eval_stack_t *stack;
    const iron_u8 *code;
    iron_u32 ip;
    iron_opcode_t opcode;
    iron_u32 opcode_size;
    iron_i32 i32_val;
    iron_stack_value_t val1, val2;
    const iron_opcode_info_t *opcode_info;

    if (!thread || !thread->current_frame || budget == 0) {
        IRON_ERROR_EXEC("No thread or current frame");
        return IRON_INTERP_ERROR;
    }

next_instruction:
    frame = thread->current_frame;
    stack = &thread->eval_stack;
    code = frame->code;
    ip = frame->ip;
    frame->instruction_ip = ip;
    
    if (ip >= frame->code_size) {
        IRON_ERROR_EXEC("IP %u out of bounds (code_size=%u)", ip, frame->code_size);
        return IRON_INTERP_ERROR;
    }
    
    /* Decode opcode */
    opcode = iron_opcode_decode(code + ip, &opcode_size);
    ip += opcode_size;
    
    if (iron_debug_should_log(IRON_LOG_TRACE, IRON_LOG_COMP_EXEC)) {
        opcode_info = iron_opcode_info(opcode);
        IRON_TRACE_EXEC("IP=%04X opcode=0x%04X %-12s stack=%u locals=%u args=%u",
                        frame->ip, opcode,
                        opcode_info ? opcode_info->name : "???",
                        stack->size,
                        frame->local_count,
                        frame->arg_count);
        if (stack->size > 0) {
            IRON_TRACE_EXEC("  Stack[0]: type=%d val=0x%llX",
                            stack->data[stack->size-1].type,
                            (unsigned long long)stack->data[stack->size-1].value.i64);
        }
        if (stack->size > 1) {
            IRON_TRACE_EXEC("  Stack[1]: type=%d val=0x%llX",
                            stack->data[stack->size-2].type,
                            (unsigned long long)stack->data[stack->size-2].value.i64);
        }
    }
    
    switch (opcode) {
        case IRON_CEE_NOP:
            break;

        case IRON_CEE_BREAK:
            frame->ip = ip;
            return IRON_INTERP_BREAK;

        /* Loading a value type produces an independent value. Only ldloca/ldarga
         * expose variable storage, which remains stable across subsequent stores.
         * The one-byte forms are the most frequent instructions and have their own cases. */
        case IRON_CEE_LDARG_0:
        case IRON_CEE_LDARG_1:
        case IRON_CEE_LDARG_2:
        case IRON_CEE_LDARG_3:
            {
                iron_u32 index = (iron_u32)(opcode - IRON_CEE_LDARG_0);

                if (index >= frame->arg_count || !push_variable_value(thread->exec_ctx, stack, frame, IRON_TRUE, index)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_LDLOC_0:
        case IRON_CEE_LDLOC_1:
        case IRON_CEE_LDLOC_2:
        case IRON_CEE_LDLOC_3:
            {
                iron_u32 index = (iron_u32)(opcode - IRON_CEE_LDLOC_0);

                if (index >= frame->local_count || !push_variable_value(thread->exec_ctx, stack, frame, IRON_FALSE, index)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_STLOC_0:
        case IRON_CEE_STLOC_1:
        case IRON_CEE_STLOC_2:
        case IRON_CEE_STLOC_3:
            {
                iron_u32 index = (iron_u32)(opcode - IRON_CEE_STLOC_0);

                if (index >= frame->local_count || stack->size <= frame->stack_base ||
                    !store_variable_value(thread->exec_ctx, &frame->locals[index], &stack->data[stack->size - 1])) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
                stack->size--;
            }
            break;

        case IRON_CEE_LDARG_S:
        case IRON_CEE_LDARG:
        case IRON_CEE_LDARGA_S:
        case IRON_CEE_LDARGA:
        case IRON_CEE_STARG_S:
        case IRON_CEE_STARG:
        case IRON_CEE_LDLOC_S:
        case IRON_CEE_LDLOC:
        case IRON_CEE_LDLOCA_S:
        case IRON_CEE_LDLOCA:
        case IRON_CEE_STLOC_S:
        case IRON_CEE_STLOC:
            {
                iron_u32 index;
                iron_bool argument;
                iron_bool address;
                iron_bool store;
                iron_stack_value_t *slot;

                argument = opcode == IRON_CEE_LDARG || opcode == IRON_CEE_LDARG_S || opcode == IRON_CEE_LDARGA || opcode == IRON_CEE_LDARGA_S ||
                           opcode == IRON_CEE_STARG || opcode == IRON_CEE_STARG_S;
                address = opcode == IRON_CEE_LDARGA || opcode == IRON_CEE_LDARGA_S || opcode == IRON_CEE_LDLOCA || opcode == IRON_CEE_LDLOCA_S;
                store = opcode == IRON_CEE_STARG || opcode == IRON_CEE_STARG_S || opcode == IRON_CEE_STLOC || opcode == IRON_CEE_STLOC_S;

                if (opcode == IRON_CEE_LDARG || opcode == IRON_CEE_LDARGA || opcode == IRON_CEE_STARG ||
                           opcode == IRON_CEE_LDLOC || opcode == IRON_CEE_LDLOCA || opcode == IRON_CEE_STLOC) {
                    if (ip > frame->code_size || frame->code_size - ip < 2) {
                        return IRON_INTERP_ERROR;
                    }
                    index = iron_read_u16_le(code + ip);
                    ip += 2;
                } else {
                    if (ip >= frame->code_size) {
                        return IRON_INTERP_ERROR;
                    }
                    index = code[ip++];
                }

                if (index >= (argument ? frame->arg_count : frame->local_count)) {
                    IRON_ERROR_EXEC("Variable index %u is out of bounds", index);
                    return IRON_INTERP_ERROR;
                }

                slot = argument ? &frame->args[index] : &frame->locals[index];
                if (store) {
                    if (stack->size <= frame->stack_base || !store_variable_value(thread->exec_ctx, slot, &stack->data[stack->size - 1])) {
                        frame->ip = ip;
                        return IRON_INTERP_ERROR;
                    }
                    iron_stack_pop(stack);
                } else if (address) {
                    const iron_runtime_type_t *declared = slot->type == IRON_VAL_I32 ? variable_type(frame, argument, index) : NULL;
                    iron_u32 width = declared ? small_primitive_width(declared->element_type) : 0;

                    if (width != 0) {
                        frame->flags |= IRON_FRAME_NARROW_ADDRESSED;
                    }
                    iron_stack_push_slot_byref(stack, slot, width);
                } else if (!push_variable_value(thread->exec_ctx, stack, frame, argument, index)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_LOCALLOC:
            {
                iron_stack_value_t size_value;
                iron_size allocation_size;
                void *memory;

                size_value = iron_stack_pop(stack);
                if (!stack_value_to_native_size(&size_value, &allocation_size)) {
                    IRON_ERROR_EXEC("localloc received an invalid native unsigned size");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                memory = iron_alloc(iron_arena_allocator(&thread->frame_arena), allocation_size == 0 ? 1 : allocation_size);
                if (!memory) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                if (allocation_size != 0) {
                    memset(memory, 0, allocation_size);
                }
                iron_stack_push_ptr(stack, memory);
            }
            break;

        /* Load constant instructions */
        case IRON_CEE_LDNULL:
            iron_stack_push_null(stack);
            break;
        case IRON_CEE_LDC_I4_M1:
            iron_stack_push_i32(stack, -1);
            break;
        case IRON_CEE_LDC_I4_0:
            iron_stack_push_i32(stack, 0);
            break;
        case IRON_CEE_LDC_I4_1:
            iron_stack_push_i32(stack, 1);
            break;
        case IRON_CEE_LDC_I4_2:
            iron_stack_push_i32(stack, 2);
            break;
        case IRON_CEE_LDC_I4_3:
            iron_stack_push_i32(stack, 3);
            break;
        case IRON_CEE_LDC_I4_4:
            iron_stack_push_i32(stack, 4);
            break;
        case IRON_CEE_LDC_I4_5:
            iron_stack_push_i32(stack, 5);
            break;
        case IRON_CEE_LDC_I4_6:
            iron_stack_push_i32(stack, 6);
            break;
        case IRON_CEE_LDC_I4_7:
            iron_stack_push_i32(stack, 7);
            break;
        case IRON_CEE_LDC_I4_8:
            iron_stack_push_i32(stack, 8);
            break;
        case IRON_CEE_LDC_I4_S:
            iron_stack_push_i32(stack, (iron_i8)code[ip++]);
            break;
        case IRON_CEE_LDC_I4:
            iron_stack_push_i32(stack, iron_read_i32_le(code + ip));
            ip += 4;
            break;
        case IRON_CEE_LDC_I8:
            iron_stack_push_i64(stack, iron_read_i64_le(code + ip));
            ip += 8;
            break;
        case IRON_CEE_LDC_R4:
            iron_stack_push_f32(stack, iron_read_f32_le(code + ip));
            ip += 4;
            break;
        case IRON_CEE_LDC_R8:
            iron_stack_push_f64(stack, iron_read_f64_le(code + ip));
            ip += 8;
            break;

        /* Stack manipulation */
        case IRON_CEE_DUP:
            if (stack->size <= frame->stack_base || !push_stack_value_copy(thread->exec_ctx, stack, &stack->data[stack->size - 1])) {
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }
            break;
        case IRON_CEE_POP:
            iron_stack_pop(stack);
            break;

        /* Indirect memory access */
        case IRON_CEE_LDIND_I1:
        case IRON_CEE_LDIND_U1:
        case IRON_CEE_LDIND_I2:
        case IRON_CEE_LDIND_U2:
        case IRON_CEE_LDIND_I4:
        case IRON_CEE_LDIND_U4:
        case IRON_CEE_LDIND_I8:
        case IRON_CEE_LDIND_I:
        case IRON_CEE_LDIND_R4:
        case IRON_CEE_LDIND_R8:
        case IRON_CEE_LDIND_REF:
            {
                void *address;
                iron_element_type_t element_type;

                val1 = iron_stack_pop(stack);
                address = stack_value_address(&val1);
                if (!address) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                switch (opcode) {
                    case IRON_CEE_LDIND_I1: element_type = IRON_TYPE_I1; break;
                    case IRON_CEE_LDIND_U1: element_type = IRON_TYPE_U1; break;
                    case IRON_CEE_LDIND_I2: element_type = IRON_TYPE_I2; break;
                    case IRON_CEE_LDIND_U2: element_type = IRON_TYPE_U2; break;
                    case IRON_CEE_LDIND_I4: element_type = IRON_TYPE_I4; break;
                    case IRON_CEE_LDIND_U4: element_type = IRON_TYPE_U4; break;
                    case IRON_CEE_LDIND_I8: element_type = IRON_TYPE_I8; break;
                    case IRON_CEE_LDIND_I: element_type = IRON_TYPE_I; break;
                    case IRON_CEE_LDIND_R4: element_type = IRON_TYPE_R4; break;
                    case IRON_CEE_LDIND_R8: element_type = IRON_TYPE_R8; break;
                    default: element_type = IRON_TYPE_OBJECT; break;
                }

                push_field_value(stack, address, element_type);
            }
            break;

        case IRON_CEE_STIND_REF:
        case IRON_CEE_STIND_I1:
        case IRON_CEE_STIND_I2:
        case IRON_CEE_STIND_I4:
        case IRON_CEE_STIND_I8:
        case IRON_CEE_STIND_R4:
        case IRON_CEE_STIND_R8:
        case IRON_CEE_STIND_I:
            {
                void *address;
                iron_element_type_t element_type;

                val2 = iron_stack_pop(stack);
                val1 = iron_stack_pop(stack);
                address = stack_value_address(&val1);
                if (!address) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                switch (opcode) {
                    case IRON_CEE_STIND_I1: element_type = IRON_TYPE_I1; break;
                    case IRON_CEE_STIND_I2: element_type = IRON_TYPE_I2; break;
                    case IRON_CEE_STIND_I4: element_type = IRON_TYPE_I4; break;
                    case IRON_CEE_STIND_I8: element_type = IRON_TYPE_I8; break;
                    case IRON_CEE_STIND_R4: element_type = IRON_TYPE_R4; break;
                    case IRON_CEE_STIND_R8: element_type = IRON_TYPE_R8; break;
                    case IRON_CEE_STIND_I: element_type = IRON_TYPE_I; break;
                    default: element_type = IRON_TYPE_OBJECT; break;
                }

                {
                    iron_stack_value_t *slot;

                    slot = stack_value_addressed_slot(&val1);
                    if (slot) {
                        store_stack_slot_element(slot, element_type, &val2);
                    } else {
                        store_field_value(NULL, address, element_type, &val2);
                    }
                }
            }
            break;

        case IRON_CEE_CPOBJ:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t source_address;
                iron_stack_value_t destination_address;
                iron_stack_value_t *source_value;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                source_address = iron_stack_pop(stack);
                destination_address = iron_stack_pop(stack);
                if (!stack_value_address(&source_address) || !stack_value_address(&destination_address)) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                type = resolve_runtime_type_token(thread, type_token);
                if (!type || !push_address_value(thread->exec_ctx, stack, &source_address, type)) {
                    IRON_ERROR_EXEC("Cannot load cpobj source for type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                source_value = iron_stack_peek(stack, 0);
                if (!source_value || !store_address_value(thread->exec_ctx, &destination_address, type, source_value)) {
                    iron_stack_pop(stack);
                    IRON_ERROR_EXEC("Cannot store cpobj destination for type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
                iron_stack_pop(stack);
            }
            break;

        case IRON_CEE_LDOBJ:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t address_value;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                address_value = iron_stack_pop(stack);
                if (!stack_value_address(&address_value)) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                type = resolve_runtime_type_token(thread, type_token);
                if (!type || !push_address_value(thread->exec_ctx, stack, &address_value, type)) {
                    IRON_ERROR_EXEC("Cannot load object for type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_STOBJ:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t value;
                iron_stack_value_t address_value;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                value = iron_stack_pop(stack);
                address_value = iron_stack_pop(stack);
                if (!stack_value_address(&address_value)) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                type = resolve_runtime_type_token(thread, type_token);
                if (!type || !store_address_value(thread->exec_ctx, &address_value, type, &value)) {
                    IRON_ERROR_EXEC("Cannot store object for type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_INITOBJ:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t address_value;
                iron_size storage_size;
                void *address;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                address_value = iron_stack_pop(stack);
                address = stack_value_address(&address_value);
                if (!address) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                type = resolve_runtime_type_token(thread, type_token);

                if (!type) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, type_token);
                }

                storage_size = iron_type_storage_size(type);

                if (storage_size == 0) {
                    IRON_ERROR_EXEC("Cannot initialize a type with zero storage size");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                {
                    iron_stack_value_t *slot;

                    slot = stack_value_addressed_slot(&address_value);
                    if (slot) {
                        iron_stack_value_t zero_value;

                        memset(&zero_value, 0, sizeof(zero_value));
                        zero_value.type = stack_value_type_for_element(type->element_type);
                        if (!store_stack_slot_value(thread->exec_ctx, slot, type, &zero_value)) {
                            IRON_ERROR_EXEC("Cannot initialize stack storage for type token 0x%08X", type_token);
                            frame->ip = ip;
                            return IRON_INTERP_ERROR;
                        }
                    } else {
                        memset(address, 0, storage_size);
                    }
                }
            }
            break;

        case IRON_CEE_CPBLK:
        case IRON_CEE_INITBLK:
            {
                iron_stack_value_t size_value;
                iron_stack_value_t source_or_value;
                iron_stack_value_t destination_value;
                iron_size block_size;
                void *destination;

                size_value = iron_stack_pop(stack);
                source_or_value = iron_stack_pop(stack);
                destination_value = iron_stack_pop(stack);
                destination = stack_value_address(&destination_value);
                if (!stack_value_to_native_size(&size_value, &block_size)) {
                    IRON_ERROR_EXEC("Block instruction received an invalid native unsigned size");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                if (block_size != 0 && !destination) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                if (frame->volatile_prefix) {
                    iron_atomic_fence_seq_cst();
                }

                if (opcode == IRON_CEE_CPBLK) {
                    void *source;

                    source = stack_value_address(&source_or_value);
                    if (block_size != 0 && !source) {
                        iron_throw_null_reference(thread);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }
                    if (block_size != 0) {
                        memmove(destination, source, block_size);
                    }
                } else if (block_size != 0) {
                    memset(destination, (iron_u8)stack_value_to_u64(&source_or_value), block_size);
                }

                if (frame->volatile_prefix) {
                    iron_atomic_fence_seq_cst();
                }
            }
            break;

        case IRON_CEE_SIZEOF:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_size storage_size;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                type = resolve_runtime_type_token(thread, type_token);
                if (!type) {
                    IRON_ERROR_EXEC("Cannot determine sizeof type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                storage_size = iron_type_storage_size(type);
                if (storage_size > INT32_MAX) {
                    IRON_ERROR_EXEC("Type token 0x%08X is too large for sizeof", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                iron_stack_push_i32(stack, (iron_i32)storage_size);
            }
            break;

        case IRON_CEE_BOX:
        case IRON_CEE_UNBOX:
        case IRON_CEE_UNBOX_ANY:
        case IRON_CEE_CASTCLASS:
        case IRON_CEE_ISINST:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t value;
                void *object;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                type = resolve_runtime_type_token(thread, type_token);

                if (!type) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, type_token);
                }

                value = iron_stack_pop(stack);
                object = value.value.obj;

                if (opcode == IRON_CEE_BOX) {
                    if (iron_type_is_managed_reference(type)) {
                        if (value.type != IRON_VAL_OBJ || !iron_managed_reference_is_assignable(thread->exec_ctx->domain, object, type)) {
                            iron_throw_invalid_cast(thread);
                            frame->ip = ip;
                            return IRON_INTERP_EXCEPTION;
                        }

                        iron_stack_push_obj(stack, object);
                    } else {
                        if (!iron_stack_value_box(thread->exec_ctx, type, &value, &object)) {
                            frame->ip = ip;
                            return IRON_INTERP_ERROR;
                        }

                        iron_stack_push_obj(stack, object);
                    }
                } else if (opcode == IRON_CEE_UNBOX_ANY && iron_type_is_managed_reference(type)) {
                    if (!iron_managed_reference_is_assignable(thread->exec_ctx->domain, object, type)) {
                        iron_throw_cast_failure(thread, iron_managed_reference_get_type(thread->exec_ctx->domain, object), type);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }

                    iron_stack_push_obj(stack, object);
                } else if (opcode == IRON_CEE_UNBOX || opcode == IRON_CEE_UNBOX_ANY) {
                    iron_runtime_type_t *nullable_argument;

                    nullable_argument = iron_type_nullable_argument(type);
                    if (nullable_argument) {
                        iron_result_t unbox_result;

                        unbox_result = iron_nullable_unbox(thread->exec_ctx, type, object, &value);
                        if (unbox_result.error == IRON_ERR_INVALID_CAST) {
                            /* A box of another type: .NET's cast message names the boxed type and Nullable<T>. */
                            iron_throw_cast_failure(thread, iron_managed_reference_get_type(thread->exec_ctx->domain, object), type);
                            frame->ip = ip;
                            return IRON_INTERP_EXCEPTION;
                        }
                        unbox_result = convert_managed_call_error(thread, unbox_result);
                        if (!IRON_RESULT_OK(unbox_result)) {
                            frame->ip = ip;
                            return unbox_result.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                        }

                        if (opcode == IRON_CEE_UNBOX) {
                            void *storage;

                            storage = value.value.obj;
                            memset(&value, 0, sizeof(value));
                            value.type = IRON_VAL_BYREF;
                            value.value.byref.ptr = storage;
                        }
                        iron_stack_push(stack, value);
                        break;
                    }

                    if (!object) {
                        iron_throw_null_reference(thread);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }

                    if (!iron_exec_unbox_compatible(iron_gc_get_type(object), type)) {
                        iron_throw_cast_failure(thread, iron_gc_get_type(object), type);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }

                    if (opcode == IRON_CEE_UNBOX) {
                        iron_stack_push_ptr(stack, object);
                    } else if (type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM) {
                        iron_bool loaded;
                        iron_u32 value_index;

                        value_index = stack->size;
                        iron_stack_push_obj(stack, object);
                        loaded = push_storage_value(thread->exec_ctx, stack, object, type);
                        if (loaded) {
                            stack->data[value_index] = iron_stack_pop(stack);
                        } else {
                            stack->size = value_index;
                        }
                        if (!loaded) {
                            frame->ip = ip;
                            return IRON_INTERP_ERROR;
                        }
                    } else {
                        iron_stack_push_obj(stack, object);
                    }
                } else {
                    iron_runtime_type_t *object_type;
                    iron_bool compatible;

                    object_type = iron_managed_reference_get_type(thread->exec_ctx->domain, object);
                    compatible = !object || (object_type && iron_type_is_assignable_to(object_type, type));
                    if (opcode == IRON_CEE_ISINST) {
                        iron_stack_push_obj(stack, compatible ? object : NULL);
                    } else if (!compatible) {
                        iron_throw_cast_failure(thread, object_type, type);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    } else {
                        iron_stack_push_obj(stack, object);
                    }
                }
            }
            break;

        /* String loading */
        case IRON_CEE_LDSTR:
            {
                iron_u32 str_token = iron_read_u32_le(code + ip);
                iron_result_t literal_result;
                void *literal = NULL;

                ip += 4;
                literal_result = iron_exec_load_literal(thread, frame->method, str_token, &literal);
                if (!IRON_RESULT_OK(literal_result)) {
                    frame->ip = ip;
                    if (literal_result.error == IRON_ERR_OUT_OF_MEMORY) {
                        return iron_throw_out_of_memory(thread);
                    }
                    literal_result = convert_managed_call_error(thread, literal_result);
                    return literal_result.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                }
                iron_stack_push_obj(stack, literal);
            }
            break;

        /* Method calls */
        case IRON_CEE_ARGLIST:
            {
                iron_vararg_handle_t *handle;
                iron_u32 fixed_argument_count;

                fixed_argument_count = frame->method->param_count;
                if ((frame->method->attrs & IRON_METHOD_STATIC) == 0) {
                    fixed_argument_count++;
                }
                if (fixed_argument_count > frame->arg_count) {
                    IRON_ERROR_EXEC("Method argument layout is inconsistent with arglist");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                handle = (iron_vararg_handle_t *)iron_alloc(iron_arena_allocator(&thread->frame_arena), sizeof(iron_vararg_handle_t));
                if (!handle) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                handle->arguments = frame->args + fixed_argument_count;
                handle->count = frame->arg_count - fixed_argument_count;
                iron_stack_push_ptr(stack, handle);
            }
            break;

        case IRON_CEE_LDFTN:
        case IRON_CEE_LDVIRTFTN:
            {
                iron_u32 method_token;
                iron_runtime_method_t *target_method;
                iron_assembly_t *target_assembly;
                iron_result_t resolve_result;

                method_token = iron_read_u32_le(code + ip);
                ip += 4;
                target_method = NULL;
                target_assembly = NULL;
                resolve_result = resolve_method_token(thread, method_token, &target_method, &target_assembly);
                if (!IRON_RESULT_OK(resolve_result) || !target_method) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, method_token);
                }

                if (opcode == IRON_CEE_LDVIRTFTN) {
                    iron_stack_value_t object_value;
                    iron_runtime_type_t *runtime_type;
                    iron_runtime_method_t *implementation;
                    void *object;

                    object_value = iron_stack_pop(stack);
                    object = object_value.value.obj;
                    if (!object) {
                        iron_throw_null_reference(thread);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }

                    runtime_type = iron_managed_reference_get_type(thread->exec_ctx->domain, object);
                    if (!runtime_type) {
                        iron_throw_invalid_cast(thread);
                        frame->ip = ip;
                        return IRON_INTERP_EXCEPTION;
                    }
                    implementation = find_virtual_implementation(runtime_type, target_method);
                    if (implementation) {
                        target_method = implementation;
                    }
                }

                iron_stack_push_method_ptr(stack, target_method);
            }
            break;

        case IRON_CEE_JMP:
            {
                iron_token_t method_token;
                iron_runtime_method_t *target_method;
                iron_assembly_t *target_assembly;
                iron_stack_value_t result;
                iron_result_t execution_result;
                iron_u32 expected_argument_count;

                method_token = iron_read_u32_le(code + ip);
                ip += 4;
                target_method = NULL;
                target_assembly = NULL;
                if (!IRON_RESULT_OK(resolve_method_token(thread, method_token, &target_method, &target_assembly)) || !target_method) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, method_token);
                }

                expected_argument_count = target_method->param_count;
                if ((target_method->attrs & IRON_METHOD_STATIC) == 0) {
                    expected_argument_count++;
                }
                if (expected_argument_count != frame->arg_count || stack->size != frame->stack_base) {
                    IRON_ERROR_EXEC("jmp target signature or evaluation stack is incompatible with the current method");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                /* The target's frame starts without IRON_FRAME_NARROW_ADDRESSED, so it gets its narrow arguments
                 * extended. */
                if ((frame->flags & IRON_FRAME_NARROW_ADDRESSED) != 0) {
                    iron_u32 argument_index;

                    for (argument_index = 0; argument_index < frame->arg_count; argument_index++) {
                        const iron_runtime_type_t *declared = frame->args[argument_index].type == IRON_VAL_I32
                                                                  ? variable_type(frame, IRON_TRUE, argument_index)
                                                                  : NULL;

                        if (declared) {
                            frame->args[argument_index].value.i32 =
                                small_primitive_value(frame->args[argument_index].value.i32, declared->element_type);
                        }
                    }
                }
                memset(&result, 0, sizeof(result));
                execution_result = iron_exec_method(thread->exec_ctx, target_method, frame->args, frame->arg_count, &result);
                if (!IRON_RESULT_OK(execution_result)) {
                    frame->ip = ip;
                    return execution_result.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                }
                if (result.type != IRON_VAL_VOID) {
                    iron_stack_push(stack, result);
                }
                frame->ip = ip;
                return IRON_INTERP_RETURN;
            }

        case IRON_CEE_CALLI:
            {
                iron_token_t signature_token;
                iron_assembly_t *assembly;
                iron_standalone_sig_row_t signature_row;
                const iron_u8 *signature_data;
                iron_u32 signature_size;
                iron_u32 parameter_count;
                iron_stack_value_t function_pointer;
                iron_runtime_method_t *target_method;
                iron_result_t call_result;

                signature_token = iron_read_u32_le(code + ip);
                ip += 4;
                assembly = get_frame_assembly(frame);
                signature_data = NULL;
                signature_size = 0;
                if (!assembly || IRON_TOKEN_TABLE(signature_token) != IRON_TABLE_STANDALONE_SIG ||
                    !IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, signature_token, &signature_row)) ||
                    !IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, signature_row.signature, &signature_data, &signature_size))) {
                    IRON_ERROR_EXEC("Cannot resolve calli signature token 0x%08X", signature_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                parameter_count = get_method_param_count_from_sig(signature_data, signature_size);
                function_pointer = iron_stack_pop(stack);
                if (function_pointer.type != IRON_VAL_METHOD_PTR || !function_pointer.value.ptr) {
                    IRON_ERROR_EXEC("calli requires a managed function pointer produced by ldftn or ldvirtftn");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                target_method = (iron_runtime_method_t *)function_pointer.value.ptr;
                if (parameter_count != target_method->param_count) {
                    IRON_ERROR_EXEC("calli signature has %u parameters but the target has %u", parameter_count, target_method->param_count);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                frame->ip = ip;
                call_result = convert_managed_call_error(
                    thread,
                    call_method(thread, target_method, target_method->declaring_type && target_method->declaring_type->module ? target_method->declaring_type->module->assembly : assembly, IRON_FALSE));
                if (!IRON_RESULT_OK(call_result)) {
                    return call_result.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_LDTOKEN:
            {
                iron_token_t token;
                iron_u32 table;
                iron_assembly_t *assembly;
                void *handle;

                token = iron_read_u32_le(code + ip);
                ip += 4;
                table = IRON_TOKEN_TABLE(token);
                assembly = get_frame_assembly(frame);
                handle = NULL;

                if (assembly && (table == IRON_TABLE_TYPE_DEF || table == IRON_TABLE_TYPE_REF)) {
                    handle = iron_type_resolve_token(assembly->module, token);
                } else if (assembly && table == IRON_TABLE_TYPE_SPEC) {
                    handle = resolve_type_spec(thread, assembly, token);
                } else if (assembly && (table == IRON_TABLE_FIELD || table == IRON_TABLE_MEMBER_REF)) {
                    handle = resolve_runtime_field(thread, assembly, token);
                } else if (table == IRON_TABLE_METHOD_DEF || table == IRON_TABLE_METHOD_SPEC || table == IRON_TABLE_MEMBER_REF) {
                    iron_runtime_method_t *method;
                    iron_assembly_t *method_assembly;

                    method = NULL;
                    method_assembly = NULL;
                    if (IRON_RESULT_OK(resolve_method_token(thread, token, &method, &method_assembly))) {
                        handle = method;
                    }
                }

                if (!handle) {
                    IRON_ERROR_EXEC("Cannot resolve runtime handle token 0x%08X", token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                iron_stack_push_ptr(stack, handle);
            }
            break;

        case IRON_CEE_MKREFANY:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t address;
                iron_stack_value_t typed_reference;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                type = resolve_runtime_type_token(thread, type_token);
                address = iron_stack_pop(stack);
                if (!type || !stack_value_address(&address)) {
                    IRON_ERROR_EXEC("Cannot create typed reference for token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                memset(&typed_reference, 0, sizeof(typed_reference));
                typed_reference.type = IRON_VAL_TYPEDREF;
                typed_reference.value.typedref.ptr = stack_value_address(&address);
                typed_reference.value.typedref.type = type;
                iron_stack_push(stack, typed_reference);
            }
            break;

        case IRON_CEE_REFANYVAL:
            {
                iron_token_t type_token;
                iron_runtime_type_t *type;
                iron_stack_value_t typed_reference;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                type = resolve_runtime_type_token(thread, type_token);
                typed_reference = iron_stack_pop(stack);
                if (!type || typed_reference.type != IRON_VAL_TYPEDREF || typed_reference.value.typedref.type != type) {
                    iron_throw_invalid_cast(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                memset(&val1, 0, sizeof(val1));
                val1.type = IRON_VAL_BYREF;
                val1.value.byref.ptr = typed_reference.value.typedref.ptr;
                iron_stack_push(stack, val1);
            }
            break;

        case IRON_CEE_REFANYTYPE:
            val1 = iron_stack_pop(stack);
            if (val1.type != IRON_VAL_TYPEDREF || !val1.value.typedref.type) {
                IRON_ERROR_EXEC("refanytype requires a typed reference");
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }
            iron_stack_push_ptr(stack, val1.value.typedref.type);
            break;

        case IRON_CEE_CALL:
            {
                iron_u32 method_token = iron_read_u32_le(code + ip);
                iron_runtime_method_t *target_method = NULL;
                iron_assembly_t *target_assembly = NULL;
                iron_result_t call_res;
                
                ip += 4;
                frame->ip = ip; /* Save IP before call */
                
                call_res = resolve_method_token(thread, method_token, 
                                                &target_method, &target_assembly);
                if (IRON_RESULT_OK(call_res) && target_method) {
                    call_res = convert_managed_call_error(thread, call_method(thread, target_method, target_assembly, IRON_FALSE));
                    if (!IRON_RESULT_OK(call_res)) {
                        return call_res.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                    }
                } else {
                    return throw_unresolved_token(thread, method_token);
                }
            }
            break;
            
        case IRON_CEE_CONSTRAINED:
            {
                iron_token_t type_token;

                type_token = iron_read_u32_le(code + ip);
                ip += 4;
                frame->constrained_type = resolve_runtime_type_token(thread, type_token);
                if (!frame->constrained_type) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, type_token);
                }

                frame->flags |= IRON_FRAME_CONSTRAINED;
                frame->prefix_pending = IRON_TRUE;
            }
            break;

        case IRON_CEE_UNALIGNED:
            frame->prefix_pending = IRON_TRUE;
            frame->unaligned_prefix = code[ip++];
            if (frame->unaligned_prefix != 1 && frame->unaligned_prefix != 2 && frame->unaligned_prefix != 4) {
                IRON_ERROR_EXEC("unaligned. prefix must specify 1, 2, or 4");
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }
            break;

        case IRON_CEE_VOLATILE:
            frame->volatile_prefix = IRON_TRUE;
            frame->prefix_pending = IRON_TRUE;
            break;

        case IRON_CEE_TAIL:
            frame->tail_prefix = IRON_TRUE;
            frame->flags |= IRON_FRAME_TAIL_CALL;
            frame->prefix_pending = IRON_TRUE;
            break;

        case IRON_CEE_NO:
            /* The verifier consumes these check-suppression flags. The runtime keeps
             * its memory-safety checks enabled for unverifiable input. */
            ip++;
            break;
            
        case IRON_CEE_READONLY:
            frame->readonly_prefix = IRON_TRUE;
            frame->prefix_pending = IRON_TRUE;
            break;
            
        case IRON_CEE_CALLVIRT:
            {
                iron_u32 method_token = iron_read_u32_le(code + ip);
                iron_runtime_method_t *target_method = NULL;
                iron_assembly_t *target_assembly = NULL;
                iron_result_t call_res;
                
                ip += 4;
                frame->ip = ip; /* Save IP before call */
                
                call_res = resolve_method_token(thread, method_token, 
                                                &target_method, &target_assembly);
                if (IRON_RESULT_OK(call_res) && target_method) {
                    iron_u32 arg_count = target_method->param_count;
                    iron_bool requires_virtual_dispatch;
                    iron_runtime_method_t *implementation;

                    implementation = NULL;

                    requires_virtual_dispatch = (target_method->attrs & IRON_METHOD_VIRTUAL) != 0 ||
                                                (target_method->declaring_type && target_method->declaring_type->kind == IRON_KIND_INTERFACE);

                    if (stack->size > arg_count) {
                        iron_stack_value_t this_val = stack->data[stack->size - arg_count - 1];
                        iron_runtime_type_t *runtime_type = NULL;
                        if ((frame->flags & IRON_FRAME_CONSTRAINED) != 0) {
                            runtime_type = frame->constrained_type;

                            if (runtime_type->kind != IRON_KIND_VALUETYPE && runtime_type->kind != IRON_KIND_ENUM) {
                                void *managed_address;
                                void *this_obj;

                                managed_address = stack_value_address(&this_val);
                                if (!managed_address) {
                                    iron_throw_null_reference(thread);
                                    frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                    frame->constrained_type = NULL;
                                    frame->ip = ip;
                                    return IRON_INTERP_EXCEPTION;
                                }

                                memcpy(&this_obj, managed_address, sizeof(this_obj));
                                if (!this_obj) {
                                    iron_throw_null_reference(thread);
                                    frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                    frame->constrained_type = NULL;
                                    frame->ip = ip;
                                    return IRON_INTERP_EXCEPTION;
                                }

                                memset(&stack->data[stack->size - arg_count - 1], 0, sizeof(iron_stack_value_t));
                                stack->data[stack->size - arg_count - 1].type = IRON_VAL_OBJ;
                                stack->data[stack->size - arg_count - 1].value.obj = this_obj;
                                this_val = stack->data[stack->size - arg_count - 1];
                                /* III.2.1: for a reference type, the pointer is dereferenced and the call is a normal
                                 * callvirt, dispatched on the object's own type. */
                                if (requires_virtual_dispatch) {
                                    runtime_type = iron_managed_reference_get_type(thread->exec_ctx->domain, this_obj);
                                    if (!runtime_type) {
                                        iron_throw_invalid_cast(thread);
                                        frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                        frame->constrained_type = NULL;
                                        frame->ip = ip;
                                        return IRON_INTERP_EXCEPTION;
                                    }
                                }
                            }
                        } else {
                            void *this_obj;

                            this_obj = this_val.type == IRON_VAL_OBJ ? this_val.value.obj : this_val.value.ptr;
                            if (!this_obj) {
                                iron_throw_null_reference(thread);
                                frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                frame->constrained_type = NULL;
                                frame->ip = ip;
                                return IRON_INTERP_EXCEPTION;
                            }

                            if (requires_virtual_dispatch) {
                                runtime_type = iron_managed_reference_get_type(thread->exec_ctx->domain, this_obj);
                                if (!runtime_type) {
                                    iron_throw_invalid_cast(thread);
                                    frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                    frame->constrained_type = NULL;
                                    frame->ip = ip;
                                    return IRON_INTERP_EXCEPTION;
                                }
                            }
                        }

                        implementation = requires_virtual_dispatch && runtime_type ? find_virtual_implementation(runtime_type, target_method) : NULL;
                        if (implementation) {
                            target_method = implementation;
                            update_method_assembly(target_method, &target_assembly);
                        }

                        /* III.2.1: a value type that does not itself implement the method, virtual or not (GetType),
                         * is boxed, a Nullable<T> as its T or as null (III.4.1). */
                        if ((frame->flags & IRON_FRAME_CONSTRAINED) != 0 && runtime_type &&
                            (runtime_type->kind == IRON_KIND_VALUETYPE || runtime_type->kind == IRON_KIND_ENUM) &&
                            target_method->declaring_type != runtime_type) {
                            void *boxed;

                            /* constrained. this is a managed pointer to the value (III.2.1), which stays on the stack
                             * while the box is allocated. */
                            if (!iron_box_storage_value(thread->exec_ctx, runtime_type, stack_value_address(&this_val), &boxed)) {
                                frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                frame->constrained_type = NULL;
                                return IRON_INTERP_ERROR;
                            }
                            if (!boxed) {
                                iron_throw_null_reference(thread);
                                frame->flags &= ~IRON_FRAME_CONSTRAINED;
                                frame->constrained_type = NULL;
                                frame->ip = ip;
                                return IRON_INTERP_EXCEPTION;
                            }

                            memset(&stack->data[stack->size - arg_count - 1], 0, sizeof(iron_stack_value_t));
                            stack->data[stack->size - arg_count - 1].type = IRON_VAL_OBJ;
                            stack->data[stack->size - arg_count - 1].value.obj = boxed;
                        }
                    } else {
                        frame->flags &= ~IRON_FRAME_CONSTRAINED;
                        frame->constrained_type = NULL;
                        return IRON_INTERP_ERROR;
                    }

                    frame->flags &= ~IRON_FRAME_CONSTRAINED;
                    frame->constrained_type = NULL;
                    
                    call_res = convert_managed_call_error(thread, call_method(thread, target_method, target_assembly, IRON_FALSE));
                    if (!IRON_RESULT_OK(call_res)) {
                        return call_res.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                    }

                } else {
                    return throw_unresolved_token(thread, method_token);
                }
            }
            break;
            
        /* Object creation */
        case IRON_CEE_NEWOBJ:
            {
                iron_u32 ctor_token = iron_read_u32_le(code + ip);
                iron_runtime_method_t *ctor_method = NULL;
                iron_assembly_t *ctor_assembly = NULL;
                iron_result_t newobj_res;
                
                ip += 4;
                frame->ip = ip;
                
                newobj_res = resolve_method_token(thread, ctor_token,
                                                  &ctor_method, &ctor_assembly);
                if (IRON_RESULT_OK(newobj_res) && ctor_method) {
                    IRON_TRACE_EXEC("newobj: method=%s param_count=%u stack_before=%u",
                                   ctor_method->name ? ctor_method->name : "?",
                                   ctor_method->param_count,
                                   stack->size);
                    newobj_res = convert_managed_call_error(thread, call_method(thread, ctor_method, ctor_assembly, IRON_TRUE));
                    IRON_TRACE_EXEC("newobj: stack_after=%u", stack->size);
                    if (!IRON_RESULT_OK(newobj_res)) {
                        return newobj_res.error == IRON_ERR_EXCEPTION ? IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                    }
                } else {
                    return throw_unresolved_token(thread, ctor_token);
                }
            }
            break;

        /* Arithmetic operations */
        case IRON_CEE_CKFINITE:
            val1 = iron_stack_pop(stack);
            if (!stack_value_is_float(&val1) || !isfinite(stack_value_to_f64(&val1))) {
                iron_throw_arithmetic(thread);
                frame->ip = ip;
                return IRON_INTERP_EXCEPTION;
            }
            iron_stack_push(stack, val1);
            break;

        case IRON_CEE_ADD_OVF:
        case IRON_CEE_ADD_OVF_UN:
        case IRON_CEE_SUB_OVF:
        case IRON_CEE_SUB_OVF_UN:
        case IRON_CEE_MUL_OVF:
        case IRON_CEE_MUL_OVF_UN:
            {
                iron_u32 width;
                iron_bool unsigned_operation;
                iron_bool succeeded;
                iron_u64 result_bits;

                val2 = iron_stack_pop(stack);
                val1 = iron_stack_pop(stack);
                width = stack_integer_width(&val1, &val2);
                unsigned_operation = opcode == IRON_CEE_ADD_OVF_UN || opcode == IRON_CEE_SUB_OVF_UN || opcode == IRON_CEE_MUL_OVF_UN;
                succeeded = IRON_FALSE;
                result_bits = 0;

                if (unsigned_operation) {
                    iron_u64 left;
                    iron_u64 right;
                    iron_u64 maximum;

                    left = stack_value_to_u64(&val1);
                    right = stack_value_to_u64(&val2);
                    maximum = width == 64 ? UINT64_MAX : UINT32_MAX;
                    if (opcode == IRON_CEE_ADD_OVF_UN) {
                        succeeded = left <= maximum && right <= maximum - left;
                        if (succeeded) {
                            result_bits = left + right;
                        }
                    } else if (opcode == IRON_CEE_SUB_OVF_UN) {
                        succeeded = left <= maximum && right <= left;
                        if (succeeded) {
                            result_bits = left - right;
                        }
                    } else {
                        succeeded = left <= maximum && right <= maximum && (right == 0 || left <= maximum / right);
                        if (succeeded) {
                            result_bits = left * right;
                        }
                    }
                } else {
                    iron_i64 left;
                    iron_i64 right;
                    iron_i64 minimum;
                    iron_i64 maximum;
                    iron_i64 result_value;

                    left = stack_value_to_i64(&val1);
                    right = stack_value_to_i64(&val2);
                    minimum = width == 64 ? INT64_MIN : INT32_MIN;
                    maximum = width == 64 ? INT64_MAX : INT32_MAX;
                    if (opcode == IRON_CEE_ADD_OVF) {
                        succeeded = checked_signed_add(left, right, minimum, maximum, &result_value);
                    } else if (opcode == IRON_CEE_SUB_OVF) {
                        succeeded = checked_signed_subtract(left, right, minimum, maximum, &result_value);
                    } else {
                        succeeded = checked_signed_multiply(left, right, minimum, maximum, &result_value);
                    }
                    if (succeeded) {
                        result_bits = (iron_u64)result_value;
                    }
                }

                if (!succeeded) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                stack_push_integer_bits(stack, result_bits, width);
            }
            break;

        case IRON_CEE_ADD:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_PTR || val1.type == IRON_VAL_BYREF || val2.type == IRON_VAL_PTR || val2.type == IRON_VAL_BYREF) {
                iron_stack_value_t *address_value;
                iron_stack_value_t *offset_value;
                iron_stack_value_t result;
                iron_size address;
                iron_i64 offset;

                address_value = val1.type == IRON_VAL_PTR || val1.type == IRON_VAL_BYREF ? &val1 : &val2;
                offset_value = address_value == &val1 ? &val2 : &val1;
                address = (iron_size)stack_value_address(address_value);
                offset = stack_value_to_i64(offset_value);
                memset(&result, 0, sizeof(result));
                result.type = address_value->type;
                if (result.type == IRON_VAL_BYREF) {
                    result.value.byref.ptr = (void *)(address + (iron_size)offset);
                    result.value.byref.stack_slot = offset == 0 ? address_value->value.byref.stack_slot : NULL;
                } else {
                    result.value.interior.ptr = (void *)(address + (iron_size)offset);
                    result.value.interior.owner = derived_pointer_owner(address_value->value.interior.owner, result.value.interior.ptr);
                }
                iron_stack_push(stack, result);
            } else if (val1.type == IRON_VAL_I32 && val2.type == IRON_VAL_I32) {
                stack_push_integer_bits(stack, (iron_u32)val1.value.i32 + (iron_u32)val2.value.i32, 32);
            } else if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, (iron_u64)stack_value_to_i64(&val1) + (iron_u64)stack_value_to_i64(&val2), 64);
            } else if (val1.type == IRON_VAL_F64 || val2.type == IRON_VAL_F64) {
                iron_stack_push_f64(stack, 
                    (val1.type == IRON_VAL_F64 ? val1.value.f64 : val1.value.f32) +
                    (val2.type == IRON_VAL_F64 ? val2.value.f64 : val2.value.f32));
            } else {
                iron_stack_push_f32(stack, val1.value.f32 + val2.value.f32);
            }
            break;
            
        case IRON_CEE_SUB:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if ((val1.type == IRON_VAL_PTR || val1.type == IRON_VAL_BYREF) && (val2.type == IRON_VAL_PTR || val2.type == IRON_VAL_BYREF)) {
                iron_size left_address;
                iron_size right_address;

                left_address = (iron_size)stack_value_address(&val1);
                right_address = (iron_size)stack_value_address(&val2);
                stack_push_integer_bits(stack, (iron_u64)(left_address - right_address), (iron_u32)(sizeof(void *) * CHAR_BIT));
            } else if (val1.type == IRON_VAL_PTR || val1.type == IRON_VAL_BYREF) {
                iron_stack_value_t result;
                iron_size address;
                iron_i64 offset;

                address = (iron_size)stack_value_address(&val1);
                offset = stack_value_to_i64(&val2);
                memset(&result, 0, sizeof(result));
                result.type = val1.type;
                if (result.type == IRON_VAL_BYREF) {
                    result.value.byref.ptr = (void *)(address - (iron_size)offset);
                    result.value.byref.stack_slot = offset == 0 ? val1.value.byref.stack_slot : NULL;
                } else {
                    result.value.interior.ptr = (void *)(address - (iron_size)offset);
                    result.value.interior.owner = derived_pointer_owner(val1.value.interior.owner, result.value.interior.ptr);
                }
                iron_stack_push(stack, result);
            } else if (val1.type == IRON_VAL_I32 && val2.type == IRON_VAL_I32) {
                stack_push_integer_bits(stack, (iron_u32)val1.value.i32 - (iron_u32)val2.value.i32, 32);
            } else if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, (iron_u64)stack_value_to_i64(&val1) - (iron_u64)stack_value_to_i64(&val2), 64);
            } else if (val1.type == IRON_VAL_F64 || val2.type == IRON_VAL_F64) {
                iron_stack_push_f64(stack,
                    (val1.type == IRON_VAL_F64 ? val1.value.f64 : (iron_f64)val1.value.f32) -
                    (val2.type == IRON_VAL_F64 ? val2.value.f64 : (iron_f64)val2.value.f32));
            } else {
                iron_stack_push_f32(stack, val1.value.f32 - val2.value.f32);
            }
            break;
            
        case IRON_CEE_MUL:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I32 && val2.type == IRON_VAL_I32) {
                stack_push_integer_bits(stack, (iron_u32)val1.value.i32 * (iron_u32)val2.value.i32, 32);
            } else if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, (iron_u64)stack_value_to_i64(&val1) * (iron_u64)stack_value_to_i64(&val2), 64);
            } else if (val1.type == IRON_VAL_F64 || val2.type == IRON_VAL_F64) {
                iron_stack_push_f64(stack,
                    (val1.type == IRON_VAL_F64 ? val1.value.f64 : (iron_f64)val1.value.f32) *
                    (val2.type == IRON_VAL_F64 ? val2.value.f64 : (iron_f64)val2.value.f32));
            } else {
                iron_stack_push_f32(stack, val1.value.f32 * val2.value.f32);
            }
            break;

        case IRON_CEE_DIV:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I32 && val2.type == IRON_VAL_I32) {
                if (val2.value.i32 == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                if (val1.value.i32 == INT32_MIN && val2.value.i32 == -1) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i32(stack, val1.value.i32 / val2.value.i32);
            } else if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_i64 dividend;
                iron_i64 divisor;

                dividend = val1.type == IRON_VAL_I64 ? val1.value.i64 : (iron_i64)val1.value.i32;
                divisor = val2.type == IRON_VAL_I64 ? val2.value.i64 : (iron_i64)val2.value.i32;
                if (divisor == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                if (dividend == INT64_MIN && divisor == -1) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i64(stack, dividend / divisor);
            } else if (val1.type == IRON_VAL_F64 || val2.type == IRON_VAL_F64) {
                iron_f64 dividend;
                iron_f64 divisor;

                dividend = val1.type == IRON_VAL_F64 ? val1.value.f64 : (iron_f64)val1.value.f32;
                divisor = val2.type == IRON_VAL_F64 ? val2.value.f64 : (iron_f64)val2.value.f32;
                iron_stack_push_f64(stack, dividend / divisor);
            } else {
                iron_stack_push_f32(stack, val1.value.f32 / val2.value.f32);
            }
            break;

        case IRON_CEE_DIV_UN:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_u64 dividend;
                iron_u64 divisor;

                dividend = val1.type == IRON_VAL_I64 ? (iron_u64)val1.value.i64 : (iron_u64)(iron_u32)val1.value.i32;
                divisor = val2.type == IRON_VAL_I64 ? (iron_u64)val2.value.i64 : (iron_u64)(iron_u32)val2.value.i32;
                if (divisor == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i64(stack, (iron_i64)(dividend / divisor));
            } else {
                iron_u32 dividend;
                iron_u32 divisor;

                dividend = (iron_u32)val1.value.i32;
                divisor = (iron_u32)val2.value.i32;
                if (divisor == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i32(stack, (iron_i32)(dividend / divisor));
            }
            break;
            
        case IRON_CEE_REM:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_i64 a = (val1.type == IRON_VAL_I64 ? val1.value.i64 : (iron_i64)val1.value.i32);
                iron_i64 b = (val2.type == IRON_VAL_I64 ? val2.value.i64 : (iron_i64)val2.value.i32);
                if (b == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                if (a == INT64_MIN && b == -1) {
                    /* As div, rem of the minimum by -1 overflows (III.3.55; measured on .NET). */
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i64(stack, a % b);
            } else if (val1.type == IRON_VAL_F64 || val2.type == IRON_VAL_F64) {
                iron_f64 a = (val1.type == IRON_VAL_F64 ? val1.value.f64 : (iron_f64)val1.value.f32);
                iron_f64 b = (val2.type == IRON_VAL_F64 ? val2.value.f64 : (iron_f64)val2.value.f32);
                iron_stack_push_f64(stack, fmod(a, b));
            } else if (val1.type == IRON_VAL_F32 || val2.type == IRON_VAL_F32) {
                iron_stack_push_f32(stack, fmodf(val1.value.f32, val2.value.f32));
            } else {
                if (val2.value.i32 == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                if (val1.value.i32 == INT32_MIN && val2.value.i32 == -1) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i32(stack, val1.value.i32 % val2.value.i32);
            }
            break;

        case IRON_CEE_REM_UN:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_u64 dividend;
                iron_u64 divisor;

                dividend = val1.type == IRON_VAL_I64 ? (iron_u64)val1.value.i64 : (iron_u64)(iron_u32)val1.value.i32;
                divisor = val2.type == IRON_VAL_I64 ? (iron_u64)val2.value.i64 : (iron_u64)(iron_u32)val2.value.i32;
                if (divisor == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i64(stack, (iron_i64)(dividend % divisor));
            } else {
                iron_u32 dividend;
                iron_u32 divisor;

                dividend = (iron_u32)val1.value.i32;
                divisor = (iron_u32)val2.value.i32;
                if (divisor == 0) {
                    iron_throw_divide_by_zero(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                iron_stack_push_i32(stack, (iron_i32)(dividend % divisor));
            }
            break;
            
        /* Bitwise operations */
        case IRON_CEE_AND:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_stack_push_i64(stack,
                    (val1.type == IRON_VAL_I64 ? val1.value.i64 : (iron_i64)val1.value.i32) &
                    (val2.type == IRON_VAL_I64 ? val2.value.i64 : (iron_i64)val2.value.i32));
            } else {
                iron_stack_push_i32(stack, val1.value.i32 & val2.value.i32);
            }
            break;

        case IRON_CEE_OR:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_stack_push_i64(stack,
                    (val1.type == IRON_VAL_I64 ? val1.value.i64 : (iron_i64)val1.value.i32) |
                    (val2.type == IRON_VAL_I64 ? val2.value.i64 : (iron_i64)val2.value.i32));
            } else {
                iron_stack_push_i32(stack, val1.value.i32 | val2.value.i32);
            }
            break;

        case IRON_CEE_XOR:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64 || val2.type == IRON_VAL_I64) {
                iron_stack_push_i64(stack,
                    (val1.type == IRON_VAL_I64 ? val1.value.i64 : (iron_i64)val1.value.i32) ^
                    (val2.type == IRON_VAL_I64 ? val2.value.i64 : (iron_i64)val2.value.i32));
            } else {
                iron_stack_push_i32(stack, val1.value.i32 ^ val2.value.i32);
            }
            break;

        case IRON_CEE_SHL:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, (iron_u64)val1.value.i64 << (val2.value.i32 & 0x3F), 64);
            } else {
                stack_push_integer_bits(stack, (iron_u32)val1.value.i32 << (val2.value.i32 & 0x1F), 32);
            }
            break;

        case IRON_CEE_SHR:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, arithmetic_shift_right_u64(val1.value.i64, (iron_u32)val2.value.i32 & 0x3FU), 64);
            } else {
                stack_push_integer_bits(stack, arithmetic_shift_right_u32(val1.value.i32, (iron_u32)val2.value.i32 & 0x1FU), 32);
            }
            break;

        case IRON_CEE_SHR_UN:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                iron_stack_push_i64(stack, (iron_i64)((iron_u64)val1.value.i64 >> (val2.value.i32 & 0x3F)));
            } else {
                iron_stack_push_i32(stack, (iron_i32)((iron_u32)val1.value.i32 >> (val2.value.i32 & 0x1F)));
            }
            break;

        case IRON_CEE_NEG:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I32) {
                stack_push_integer_bits(stack, 0U - (iron_u32)val1.value.i32, 32);
            } else if (val1.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, 0ULL - (iron_u64)val1.value.i64, 64);
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_f32(stack, -val1.value.f32);
            } else {
                iron_stack_push_f64(stack, -val1.value.f64);
            }
            break;

        case IRON_CEE_NOT:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                stack_push_integer_bits(stack, ~(iron_u64)val1.value.i64, 64);
            } else {
                stack_push_integer_bits(stack, ~(iron_u32)val1.value.i32, 32);
            }
            break;
            
        /* Comparison operations */
        case IRON_CEE_CEQ:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            iron_stack_push_i32(stack, stack_values_equal(&val1, &val2) ? 1 : 0);
            break;
            
        case IRON_CEE_CGT:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            iron_stack_push_i32(stack, stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER, IRON_FALSE) ? 1 : 0);
            break;
            
        case IRON_CEE_CLT:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            iron_stack_push_i32(stack, stack_values_compare(&val1, &val2, IRON_COMPARE_LESS, IRON_FALSE) ? 1 : 0);
            break;
            
        case IRON_CEE_CGT_UN:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            iron_stack_push_i32(stack, stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER, IRON_TRUE) ? 1 : 0);
            break;
            
        case IRON_CEE_CLT_UN:
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            iron_stack_push_i32(stack, stack_values_compare(&val1, &val2, IRON_COMPARE_LESS, IRON_TRUE) ? 1 : 0);
            break;
            
        /* Branch instructions */
        case IRON_CEE_BR:
            i32_val = iron_read_i32_le(code + ip);
            ip += 4 + i32_val;
            break;
            
        case IRON_CEE_BR_S:
            i32_val = (iron_i8)code[ip++];
            ip += i32_val;
            break;
            
        case IRON_CEE_BRFALSE:
        case IRON_CEE_BRTRUE:
            i32_val = iron_read_i32_le(code + ip);
            ip += 4;
            val1 = iron_stack_pop(stack);
            if ((opcode == IRON_CEE_BRFALSE && stack_value_is_zero(&val1)) ||
                (opcode == IRON_CEE_BRTRUE && !stack_value_is_zero(&val1))) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BRFALSE_S:
        case IRON_CEE_BRTRUE_S:
            i32_val = (iron_i8)code[ip++];
            val1 = iron_stack_pop(stack);
            if ((opcode == IRON_CEE_BRFALSE_S && stack_value_is_zero(&val1)) ||
                (opcode == IRON_CEE_BRTRUE_S && !stack_value_is_zero(&val1))) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BEQ:
        case IRON_CEE_BEQ_S:
            if (opcode == IRON_CEE_BEQ) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_equal(&val1, &val2)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BNE_UN:
        case IRON_CEE_BNE_UN_S:
            if (opcode == IRON_CEE_BNE_UN) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (!stack_values_equal(&val1, &val2)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BGE:
        case IRON_CEE_BGE_S:
            if (opcode == IRON_CEE_BGE) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER_OR_EQUAL, IRON_FALSE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BGT:
        case IRON_CEE_BGT_S:
            if (opcode == IRON_CEE_BGT) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER, IRON_FALSE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BLE:
        case IRON_CEE_BLE_S:
            if (opcode == IRON_CEE_BLE) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_LESS_OR_EQUAL, IRON_FALSE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BLT:
        case IRON_CEE_BLT_S:
            if (opcode == IRON_CEE_BLT) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_LESS, IRON_FALSE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BGE_UN:
        case IRON_CEE_BGE_UN_S:
            if (opcode == IRON_CEE_BGE_UN) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER_OR_EQUAL, IRON_TRUE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BGT_UN:
        case IRON_CEE_BGT_UN_S:
            if (opcode == IRON_CEE_BGT_UN) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_GREATER, IRON_TRUE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BLE_UN:
        case IRON_CEE_BLE_UN_S:
            if (opcode == IRON_CEE_BLE_UN) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_LESS_OR_EQUAL, IRON_TRUE)) {
                ip += i32_val;
            }
            break;
            
        case IRON_CEE_BLT_UN:
        case IRON_CEE_BLT_UN_S:
            if (opcode == IRON_CEE_BLT_UN) {
                i32_val = iron_read_i32_le(code + ip);
                ip += 4;
            } else {
                i32_val = (iron_i8)code[ip++];
            }
            val2 = iron_stack_pop(stack);
            val1 = iron_stack_pop(stack);
            if (stack_values_compare(&val1, &val2, IRON_COMPARE_LESS, IRON_TRUE)) {
                ip += i32_val;
            }
            break;

        case IRON_CEE_SWITCH:
            {
                iron_u32 count;
                iron_u32 table_size;
                iron_u32 base;
                iron_i32 index;

                if (ip > frame->code_size || frame->code_size - ip < 4) {
                    IRON_ERROR_EXEC("Truncated switch instruction");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                count = iron_read_u32_le(code + ip);
                ip += 4;
                if (count > (frame->code_size - ip) / 4) {
                    IRON_ERROR_EXEC("Switch table exceeds the method body");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                table_size = count * 4;
                base = ip + table_size;
                index = iron_stack_pop_i32(stack);
                if (index >= 0 && (iron_u32)index < count) {
                    iron_u32 target;
                    iron_i32 displacement;

                    displacement = iron_read_i32_le(code + ip + (iron_u32)index * 4);
                    if (!checked_instruction_target(base, displacement, frame->code_size, &target)) {
                        IRON_ERROR_EXEC("Switch target is outside the method body");
                        frame->ip = ip;
                        return IRON_INTERP_ERROR;
                    }
                    ip = target;
                } else {
                    ip = base;
                }
            }
            break;
            
        /* Return */
        case IRON_CEE_RET:
            frame->ip = ip;
            return IRON_INTERP_RETURN;
            
        /* Conversion instructions */
        case IRON_CEE_CONV_OVF_I1:
        case IRON_CEE_CONV_OVF_I1_UN:
        case IRON_CEE_CONV_OVF_U1:
        case IRON_CEE_CONV_OVF_U1_UN:
        case IRON_CEE_CONV_OVF_I2:
        case IRON_CEE_CONV_OVF_I2_UN:
        case IRON_CEE_CONV_OVF_U2:
        case IRON_CEE_CONV_OVF_U2_UN:
        case IRON_CEE_CONV_OVF_I4:
        case IRON_CEE_CONV_OVF_I4_UN:
        case IRON_CEE_CONV_OVF_U4:
        case IRON_CEE_CONV_OVF_U4_UN:
        case IRON_CEE_CONV_OVF_I8:
        case IRON_CEE_CONV_OVF_I8_UN:
        case IRON_CEE_CONV_OVF_U8:
        case IRON_CEE_CONV_OVF_U8_UN:
        case IRON_CEE_CONV_OVF_I:
        case IRON_CEE_CONV_OVF_I_UN:
        case IRON_CEE_CONV_OVF_U:
        case IRON_CEE_CONV_OVF_U_UN:
            {
                iron_u32 target_width;
                iron_bool target_unsigned;
                iron_bool source_unsigned;

                val1 = iron_stack_pop(stack);
                target_width = (iron_u32)(sizeof(void *) * CHAR_BIT);
                target_unsigned = IRON_FALSE;

                switch (opcode) {
                    case IRON_CEE_CONV_OVF_I1:
                    case IRON_CEE_CONV_OVF_I1_UN:
                        target_width = 8;
                        break;
                    case IRON_CEE_CONV_OVF_U1:
                    case IRON_CEE_CONV_OVF_U1_UN:
                        target_width = 8;
                        target_unsigned = IRON_TRUE;
                        break;
                    case IRON_CEE_CONV_OVF_I2:
                    case IRON_CEE_CONV_OVF_I2_UN:
                        target_width = 16;
                        break;
                    case IRON_CEE_CONV_OVF_U2:
                    case IRON_CEE_CONV_OVF_U2_UN:
                        target_width = 16;
                        target_unsigned = IRON_TRUE;
                        break;
                    case IRON_CEE_CONV_OVF_I4:
                    case IRON_CEE_CONV_OVF_I4_UN:
                        target_width = 32;
                        break;
                    case IRON_CEE_CONV_OVF_U4:
                    case IRON_CEE_CONV_OVF_U4_UN:
                        target_width = 32;
                        target_unsigned = IRON_TRUE;
                        break;
                    case IRON_CEE_CONV_OVF_I8:
                    case IRON_CEE_CONV_OVF_I8_UN:
                        target_width = 64;
                        break;
                    case IRON_CEE_CONV_OVF_U8:
                    case IRON_CEE_CONV_OVF_U8_UN:
                        target_width = 64;
                        target_unsigned = IRON_TRUE;
                        break;
                    case IRON_CEE_CONV_OVF_U:
                    case IRON_CEE_CONV_OVF_U_UN:
                        target_unsigned = IRON_TRUE;
                        break;
                    default:
                        break;
                }

                source_unsigned = opcode == IRON_CEE_CONV_OVF_I1_UN || opcode == IRON_CEE_CONV_OVF_U1_UN ||
                                  opcode == IRON_CEE_CONV_OVF_I2_UN || opcode == IRON_CEE_CONV_OVF_U2_UN ||
                                  opcode == IRON_CEE_CONV_OVF_I4_UN || opcode == IRON_CEE_CONV_OVF_U4_UN ||
                                  opcode == IRON_CEE_CONV_OVF_I8_UN || opcode == IRON_CEE_CONV_OVF_U8_UN ||
                                  opcode == IRON_CEE_CONV_OVF_I_UN || opcode == IRON_CEE_CONV_OVF_U_UN;
                if (!checked_convert_integer(stack, &val1, target_width, target_unsigned, source_unsigned)) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
            }
            break;

        case IRON_CEE_CONV_I1:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_i1(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_i1(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)(iron_i8)stack_value_to_i64(&val1));
            }
            break;
        case IRON_CEE_CONV_I2:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_i2(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_i2(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)(iron_i16)stack_value_to_i64(&val1));
            }
            break;
        case IRON_CEE_CONV_I4:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_i4(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_i4(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)stack_value_to_i64(&val1));
            }
            break;
        case IRON_CEE_CONV_I8:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i64(stack, ir_conv_r8_i8(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i64(stack, ir_conv_r4_i8(val1.value.f32));
            } else {
                iron_stack_push_i64(stack, stack_value_to_i64(&val1));
            }
            break;
        case IRON_CEE_CONV_U1:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_u1(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_u1(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)(iron_u8)stack_value_to_u64(&val1));
            }
            break;
        case IRON_CEE_CONV_U2:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_u2(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_u2(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)(iron_u16)stack_value_to_u64(&val1));
            }
            break;
        case IRON_CEE_CONV_U4:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i32(stack, ir_conv_r8_u4(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i32(stack, ir_conv_r4_u4(val1.value.f32));
            } else {
                iron_stack_push_i32(stack, (iron_i32)(iron_u32)stack_value_to_u64(&val1));
            }
            break;
        case IRON_CEE_CONV_U8:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_F64) {
                iron_stack_push_i64(stack, ir_conv_r8_u8(val1.value.f64));
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_i64(stack, ir_conv_r4_u8(val1.value.f32));
            } else {
                iron_stack_push_i64(stack, (iron_i64)stack_value_to_u64(&val1));
            }
            break;
        case IRON_CEE_CONV_R4:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                iron_stack_push_f32(stack, (iron_f32)val1.value.i64);
            } else if (val1.type == IRON_VAL_F64) {
                iron_stack_push_f32(stack, (iron_f32)val1.value.f64);
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_f32(stack, val1.value.f32);
            } else {
                iron_stack_push_f32(stack, (iron_f32)val1.value.i32);
            }
            break;
        case IRON_CEE_CONV_R8:
            val1 = iron_stack_pop(stack);
            if (val1.type == IRON_VAL_I64) {
                iron_stack_push_f64(stack, (iron_f64)val1.value.i64);
            } else if (val1.type == IRON_VAL_F64) {
                iron_stack_push_f64(stack, val1.value.f64);
            } else if (val1.type == IRON_VAL_F32) {
                iron_stack_push_f64(stack, (iron_f64)val1.value.f32);
            } else {
                iron_stack_push_f64(stack, (iron_f64)val1.value.i32);
            }
            break;
        case IRON_CEE_CONV_R_UN:
            val1 = iron_stack_pop(stack);
            iron_stack_push_f64(stack, (iron_f64)stack_value_to_u64(&val1));
            break;
        case IRON_CEE_CONV_I:
            val1 = iron_stack_pop(stack);
            if (stack_value_is_float(&val1)) {
                iron_f64 real = stack_value_to_f64(&val1);

                stack_push_integer_bits(stack, sizeof(void *) == 8 ? (iron_u64)ir_conv_r8_i8(real) : (iron_u64)(iron_u32)ir_conv_r8_i4(real),
                                        (iron_u32)(sizeof(void *) * CHAR_BIT));
            } else {
                stack_push_integer_bits(stack, (iron_u64)stack_value_to_i64(&val1), (iron_u32)(sizeof(void *) * CHAR_BIT));
            }
            break;
        case IRON_CEE_CONV_U:
            val1 = iron_stack_pop(stack);
            if (stack_value_is_float(&val1)) {
                iron_f64 real = stack_value_to_f64(&val1);

                stack_push_integer_bits(stack, sizeof(void *) == 8 ? (iron_u64)ir_conv_r8_u8(real) : (iron_u64)(iron_u32)ir_conv_r8_u4(real),
                                        (iron_u32)(sizeof(void *) * CHAR_BIT));
            } else {
                stack_push_integer_bits(stack, stack_value_to_u64(&val1), (iron_u32)(sizeof(void *) * CHAR_BIT));
            }
            break;
        /* Array creation */
        case IRON_CEE_NEWARR:
            {
                iron_u32 type_token = iron_read_u32_le(code + ip);
                iron_stack_value_t len_val;
                iron_i32 length;
                iron_runtime_type_t *element_type = NULL;
                void *array_obj = NULL;
                
                ip += 4;
                
                /* Pop array length from stack */
                len_val = iron_stack_pop(stack);
                length = len_val.value.i32;
                IRON_TRACE_EXEC("newarr: type_token=0x%08X length=%d (val_type=%d)", 
                               type_token, length, len_val.type);
                
                if (length < 0) {
                    iron_throw_overflow(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                element_type = resolve_runtime_type_token(thread, type_token);
                
                if (!element_type) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, type_token);
                }
                
                frame->ip = ip;
                if ((iron_u32)length > IRON_ARRAY_MAX_LENGTH) {
                    return iron_throw_new(thread, "System.OutOfMemoryException", "Array dimensions exceeded supported range.") ? IRON_INTERP_EXCEPTION
                                                                                                                                 : IRON_INTERP_ERROR;
                }
                array_obj = iron_gc_alloc_array(thread->exec_ctx, element_type, (iron_u32)length);
                if (!array_obj) {
                    return iron_throw_out_of_memory(thread);
                }
                
                iron_stack_push_obj(stack, array_obj);
            }
            break;
            
        /* Array element access */
        case IRON_CEE_LDELEM_I1:
        case IRON_CEE_LDELEM_U1:
        case IRON_CEE_LDELEM_I2:
        case IRON_CEE_LDELEM_U2:
        case IRON_CEE_LDELEM_I4:
        case IRON_CEE_LDELEM_U4:
        case IRON_CEE_LDELEM_I8:
        case IRON_CEE_LDELEM_I:
        case IRON_CEE_LDELEM_R4:
        case IRON_CEE_LDELEM_R8:
            {
                iron_i32 index;
                void *arr;
                iron_u8 *element;

                index = iron_stack_pop_i32(stack);
                arr = iron_stack_pop_obj(stack);
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                if (index < 0 || (iron_u32)index >= iron_array_get_length(arr)) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                element = (iron_u8 *)iron_array_get_data(arr) + (iron_size)index * iron_array_get_element_size(arr);
                switch (opcode) {
                    case IRON_CEE_LDELEM_I1:
                        iron_stack_push_i32(stack, (iron_i32)*(iron_i8 *)element);
                        break;
                    case IRON_CEE_LDELEM_U1:
                        iron_stack_push_i32(stack, (iron_i32)*(iron_u8 *)element);
                        break;
                    case IRON_CEE_LDELEM_I2:
                        {
                            iron_i16 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i32(stack, (iron_i32)value);
                        }
                        break;
                    case IRON_CEE_LDELEM_U2:
                        {
                            iron_u16 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i32(stack, (iron_i32)value);
                        }
                        break;
                    case IRON_CEE_LDELEM_I4:
                    case IRON_CEE_LDELEM_U4:
                        {
                            iron_i32 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i32(stack, value);
                        }
                        break;
                    case IRON_CEE_LDELEM_I8:
                        {
                            iron_i64 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i64(stack, value);
                        }
                        break;
                    case IRON_CEE_LDELEM_I:
                        if (sizeof(void *) == 8) {
                            iron_i64 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i64(stack, value);
                        } else {
                            iron_i32 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_i32(stack, value);
                        }
                        break;
                    case IRON_CEE_LDELEM_R4:
                        {
                            iron_f32 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_f32(stack, value);
                        }
                        break;
                    case IRON_CEE_LDELEM_R8:
                        {
                            iron_f64 value;
                            memcpy(&value, element, sizeof(value));
                            iron_stack_push_f64(stack, value);
                        }
                        break;
                    default:
                        break;
                }
            }
            break;

        case IRON_CEE_STELEM_I:
        case IRON_CEE_STELEM_I1:
        case IRON_CEE_STELEM_I2:
        case IRON_CEE_STELEM_I4:
        case IRON_CEE_STELEM_I8:
        case IRON_CEE_STELEM_R4:
        case IRON_CEE_STELEM_R8:
            {
                iron_stack_value_t value;
                iron_i32 index;
                void *arr;
                iron_u8 *element;

                value = iron_stack_pop(stack);
                index = iron_stack_pop_i32(stack);
                arr = iron_stack_pop_obj(stack);
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                if (index < 0 || (iron_u32)index >= iron_array_get_length(arr)) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                element = (iron_u8 *)iron_array_get_data(arr) + (iron_size)index * iron_array_get_element_size(arr);
                switch (opcode) {
                    case IRON_CEE_STELEM_I1:
                        *element = (iron_u8)value.value.i32;
                        break;
                    case IRON_CEE_STELEM_I2:
                        {
                            iron_u16 converted;
                            converted = (iron_u16)value.value.i32;
                            memcpy(element, &converted, sizeof(converted));
                        }
                        break;
                    case IRON_CEE_STELEM_I4:
                        memcpy(element, &value.value.i32, sizeof(value.value.i32));
                        break;
                    case IRON_CEE_STELEM_I8:
                        memcpy(element, &value.value.i64, sizeof(value.value.i64));
                        break;
                    case IRON_CEE_STELEM_I:
                        if (sizeof(void *) == 8) {
                            iron_i64 converted;
                            converted = stack_value_to_i64(&value);
                            memcpy(element, &converted, sizeof(converted));
                        } else {
                            iron_i32 converted;
                            converted = (iron_i32)stack_value_to_i64(&value);
                            memcpy(element, &converted, sizeof(converted));
                        }
                        break;
                    case IRON_CEE_STELEM_R4:
                        {
                            iron_f32 converted;
                            converted = value.type == IRON_VAL_F32 ? value.value.f32 : (iron_f32)value.value.f64;
                            memcpy(element, &converted, sizeof(converted));
                        }
                        break;
                    case IRON_CEE_STELEM_R8:
                        {
                            iron_f64 converted;
                            converted = value.type == IRON_VAL_F32 ? (iron_f64)value.value.f32 : value.value.f64;
                            memcpy(element, &converted, sizeof(converted));
                        }
                        break;
                    default:
                        break;
                }
            }
            break;

        case IRON_CEE_LDELEM_REF:
            {
                iron_i32 index = iron_stack_pop_i32(stack);
                void *arr = iron_stack_pop_obj(stack);
                iron_u32 arr_len;
                iron_runtime_type_t *element_type;
                void **elements;
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                arr_len = iron_array_get_length(arr);
                if (index < 0 || (iron_u32)index >= arr_len) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                element_type = iron_array_get_element_type(arr);
                if (!element_type || !iron_type_is_managed_reference(element_type)) {
                    IRON_ERROR_EXEC("ldelem.ref used with a non-reference array");
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
                elements = (void **)iron_array_get_data(arr);
                iron_stack_push_obj(stack, elements[index]);
            }
            break;
            
        case IRON_CEE_STELEM_REF:
            {
                void *value = iron_stack_pop_obj(stack);
                iron_i32 index = iron_stack_pop_i32(stack);
                void *arr = iron_stack_pop_obj(stack);
                iron_u32 arr_len;
                iron_runtime_type_t *element_type;
                void *element_storage;
                iron_stack_value_t value_storage;
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                arr_len = iron_array_get_length(arr);
                if (index < 0 || (iron_u32)index >= arr_len) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                element_type = iron_array_get_element_type(arr);
                element_storage = (iron_u8 *)iron_array_get_data(arr) + (iron_size)index * iron_array_get_element_size(arr);
                memset(&value_storage, 0, sizeof(value_storage));
                value_storage.type = IRON_VAL_OBJ;
                value_storage.value.obj = value;
                if (!element_type || !iron_type_is_managed_reference(element_type) || !store_storage_value(arr, element_storage, element_type, &value_storage)) {
                    frame->ip = ip;
                    return iron_throw_new(thread, "System.ArrayTypeMismatchException", "Attempted to access an element as a type incompatible with the array.") ?
                           IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                }
            }
            break;
            
        case IRON_CEE_STELEM:
            {
                iron_u32 type_token = iron_read_u32_le(code + ip);
                iron_stack_value_t value_val = iron_stack_pop(stack);
                iron_stack_value_t index_val = iron_stack_pop(stack);
                iron_stack_value_t arr_val = iron_stack_pop(stack);
                iron_i32 index = index_val.value.i32;
                void *arr = (arr_val.type == IRON_VAL_OBJ) ? arr_val.value.obj : arr_val.value.ptr;
                iron_u32 arr_len;
                iron_runtime_type_t *element_type;
                void *element_storage;

                ip += 4;
                
                IRON_TRACE_EXEC("stelem: arr=%p index=%d value_type=%d", arr, index, value_val.type);
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                arr_len = iron_array_get_length(arr);
                IRON_TRACE_EXEC("stelem: arr_len=%u", arr_len);
                if (index < 0 || (iron_u32)index >= arr_len) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                element_type = iron_array_get_element_type(arr);
                element_storage = (iron_u8 *)iron_array_get_data(arr) + (iron_size)index * iron_array_get_element_size(arr);
                if (!element_type || !store_storage_value(arr, element_storage, element_type, &value_val)) {
                    frame->ip = ip;
                    /* III.4.26: on an array of a reference type stelem behaves as stelem.ref, whose store of a value
                     * the element type does not accept raises ArrayTypeMismatchException. */
                    if (element_type && iron_type_is_managed_reference(element_type) && value_val.type == IRON_VAL_OBJ) {
                        return iron_throw_new(thread, "System.ArrayTypeMismatchException", "Attempted to access an element as a type incompatible with the array.") ?
                               IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                    }
                    IRON_ERROR_EXEC("Cannot store array element for type token 0x%08X", type_token);
                    return IRON_INTERP_ERROR;
                }
            }
            break;
            
        case IRON_CEE_LDELEMA:
            /* Load element address - type token follows */
            {
                iron_u32 type_token = iron_read_u32_le(code + ip);
                iron_stack_value_t index_val = iron_stack_pop(stack);
                iron_stack_value_t arr_val = iron_stack_pop(stack);
                iron_i32 index = index_val.value.i32;
                void *arr = (arr_val.type == IRON_VAL_OBJ) ? arr_val.value.obj : arr_val.value.ptr;
                iron_u32 arr_len;
                
                ip += 4;
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                arr_len = iron_array_get_length(arr);
                if (index < 0 || (iron_u32)index >= arr_len) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                if (!frame->readonly_prefix) {
                    iron_runtime_type_t *requested = resolve_runtime_type_token(thread, type_token);
                    iron_runtime_type_t *exact;

                    if (!requested) {
                        frame->ip = ip;
                        return throw_unresolved_token(thread, type_token);
                    }
                    exact = iron_exec_ldelema_exact_type(requested);
                    if (exact && iron_array_get_element_type(arr) != exact) {
                        frame->ip = ip;
                        return iron_throw_new(thread, "System.ArrayTypeMismatchException", "Attempted to access an element as a type incompatible with the array.") ?
                               IRON_INTERP_EXCEPTION : IRON_INTERP_ERROR;
                    }
                }
                
                /* Push address of element (pointer-sized elements) */
                {
                    iron_u8 *elements = (iron_u8 *)iron_array_get_data(arr);
                    iron_stack_value_t addr_val;
                    memset(&addr_val, 0, sizeof(addr_val));
                    addr_val.type = IRON_VAL_PTR;
                    addr_val.value.interior.ptr = elements + (iron_size)index * iron_array_get_element_size(arr);
                    addr_val.value.interior.owner = arr;
                    iron_stack_push(stack, addr_val);
                }
            }
            break;
            
        case IRON_CEE_LDELEM:
            {
                iron_u32 type_token = iron_read_u32_le(code + ip);
                iron_stack_value_t index_val = iron_stack_pop(stack);
                iron_stack_value_t arr_val = iron_stack_pop(stack);
                iron_i32 index = index_val.value.i32;
                void *arr = (arr_val.type == IRON_VAL_OBJ) ? arr_val.value.obj : arr_val.value.ptr;
                iron_u32 arr_len;
                iron_runtime_type_t *element_type;
                void *element_storage;
                
                ip += 4;
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                arr_len = iron_array_get_length(arr);
                if (index < 0 || (iron_u32)index >= arr_len) {
                    iron_throw_index_out_of_range(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                element_type = iron_array_get_element_type(arr);
                element_storage = (iron_u8 *)iron_array_get_data(arr) + (iron_size)index * iron_array_get_element_size(arr);
                if (!element_type || !push_storage_value(thread->exec_ctx, stack, element_storage, element_type)) {
                    IRON_ERROR_EXEC("Cannot load array element for type token 0x%08X", type_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;
            
        case IRON_CEE_LDLEN:
            {
                void *arr = iron_stack_pop_obj(stack);
                
                if (!arr) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                iron_stack_push_i32(stack, (iron_i32)iron_array_get_length(arr));
            }
            break;
        
        /* Field access */
        case IRON_CEE_LDSFLD:
        case IRON_CEE_LDSFLDA:
            {
                iron_u32 field_token;
                iron_assembly_t *assembly;
                iron_runtime_field_t *field;
                iron_result_t init_result;
                void *field_address;

                field_token = iron_read_u32_le(code + ip);
                ip += 4;
                assembly = get_frame_assembly(frame);
                field = resolve_runtime_field(thread, assembly, field_token);
                if (!field || !field->declaring_type || (field->attrs & IRON_FIELD_STATIC) == 0) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, field_token);
                }

                init_result = iron_type_init_static(field->declaring_type, thread->exec_ctx);
                if (!IRON_RESULT_OK(init_result)) {
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                field_address = static_field_address(thread, field);
                if (!field_address) {
                    frame->ip = ip;
                    if (iron_field_is_thread_static(field)) {
                        return iron_throw_out_of_memory(thread);
                    }
                    IRON_ERROR_EXEC("Static field token 0x%08X has no storage", field_token);
                    return IRON_INTERP_ERROR;
                }

                if (opcode == IRON_CEE_LDSFLDA) {
                    iron_stack_push_ptr(stack, field_address);
                } else {
                    if (!iron_field_get_type(field) || !push_storage_value(thread->exec_ctx, stack, field_address, iron_field_get_type(field))) {
                        IRON_ERROR_EXEC("Failed to load static field token 0x%08X", field_token);
                        frame->ip = ip;
                        return IRON_INTERP_ERROR;
                    }
                }
            }
            break;

        case IRON_CEE_STSFLD:
            {
                iron_u32 field_token;
                iron_assembly_t *assembly;
                iron_runtime_field_t *field;
                iron_result_t init_result;
                iron_stack_value_t value;
                void *field_address;

                field_token = iron_read_u32_le(code + ip);
                ip += 4;
                assembly = get_frame_assembly(frame);
                field = resolve_runtime_field(thread, assembly, field_token);
                if (!field || !field->declaring_type || (field->attrs & IRON_FIELD_STATIC) == 0) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, field_token);
                }

                /* The value stays on the evaluation stack, rooted, while the type initializer runs and allocates. */
                init_result = iron_type_init_static(field->declaring_type, thread->exec_ctx);
                if (!IRON_RESULT_OK(init_result)) {
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                value = iron_stack_pop(stack);

                field_address = static_field_address(thread, field);
                if (!field_address) {
                    frame->ip = ip;
                    if (iron_field_is_thread_static(field)) {
                        return iron_throw_out_of_memory(thread);
                    }
                    IRON_ERROR_EXEC("Static field token 0x%08X has no storage", field_token);
                    return IRON_INTERP_ERROR;
                }

                if (!iron_field_get_type(field) || !store_storage_value(NULL, field_address, iron_field_get_type(field), &value)) {
                    IRON_ERROR_EXEC("Failed to store static field token 0x%08X", field_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;

        case IRON_CEE_LDFLD:
            {
                iron_u32 field_token = iron_read_u32_le(code + ip);
                iron_stack_value_t obj_val;
                void *obj;
                void *owner;
                iron_assembly_t *assembly;
                iron_runtime_field_t *field;
                void *field_address;
                
                ip += 4;
                
                obj_val = iron_stack_pop(stack);
                obj = (obj_val.type == IRON_VAL_PTR) ? obj_val.value.ptr : obj_val.value.obj;
                
                if (!obj) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }

                assembly = get_frame_assembly(frame);
                field = resolve_runtime_field(thread, assembly, field_token);
                if (!field) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, field_token);
                }
                field = bind_runtime_field(obj, obj_val.type, field);

                if (!instance_field_fits_object(thread->exec_ctx, &obj_val, obj, field, &owner)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                field_address = (iron_u8 *)obj + field->offset;
                IRON_TRACE_EXEC("ldfld: token=0x%08X field_type=0x%02X offset=%u obj=%p", field_token, field->element_type, field->offset, obj);
                if (!iron_field_get_type(field) || !push_storage_value(thread->exec_ctx, stack, field_address, iron_field_get_type(field))) {
                    IRON_ERROR_EXEC("Failed to load field token 0x%08X", field_token);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;
            
        case IRON_CEE_LDFLDA:
            /* Load field address */
            {
                iron_u32 field_token = iron_read_u32_le(code + ip);
                iron_stack_value_t obj_val;
                void *obj;
                void *owner;
                iron_assembly_t *assembly;
                iron_runtime_field_t *field;
                
                ip += 4;
                
                obj_val = iron_stack_pop(stack);
                obj = (obj_val.type == IRON_VAL_PTR) ? obj_val.value.ptr : obj_val.value.obj;
                
                if (!obj) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                assembly = get_frame_assembly(frame);
                field = resolve_runtime_field(thread, assembly, field_token);
                if (!field) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, field_token);
                }
                field = bind_runtime_field(obj, obj_val.type, field);

                if (!instance_field_fits_object(thread->exec_ctx, &obj_val, obj, field, &owner)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
                
                {
                    iron_stack_value_t addr_val;
                    memset(&addr_val, 0, sizeof(addr_val));
                    addr_val.type = IRON_VAL_PTR;
                    addr_val.value.interior.ptr = (iron_u8 *)obj + field->offset;
                    addr_val.value.interior.owner = owner;
                    iron_stack_push(stack, addr_val);
                }
            }
            break;
            
        case IRON_CEE_STFLD:
            {
                iron_u32 field_token = iron_read_u32_le(code + ip);
                iron_stack_value_t value_val;
                iron_stack_value_t obj_val;
                void *obj;
                void *owner;
                iron_assembly_t *assembly;
                iron_runtime_field_t *field;
                void *field_address;
                
                ip += 4;
                
                /* Pop value first, then object */
                value_val = iron_stack_pop(stack);
                obj_val = iron_stack_pop(stack);
                obj = (obj_val.type == IRON_VAL_PTR) ? obj_val.value.ptr : obj_val.value.obj;
                
                if (!obj) {
                    iron_throw_null_reference(thread);
                    frame->ip = ip;
                    return IRON_INTERP_EXCEPTION;
                }
                
                assembly = get_frame_assembly(frame);
                field = resolve_runtime_field(thread, assembly, field_token);
                if (!field) {
                    frame->ip = ip;
                    return throw_unresolved_token(thread, field_token);
                }
                field = bind_runtime_field(obj, obj_val.type, field);

                if (!instance_field_fits_object(thread->exec_ctx, &obj_val, obj, field, &owner)) {
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }

                field_address = (iron_u8 *)obj + field->offset;
                IRON_TRACE_EXEC("stfld: token=0x%08X field_type=0x%02X offset=%u value=%d obj=%p", field_token, field->element_type, field->offset, value_val.value.i32, obj);
                if (!iron_field_get_type(field) || !store_storage_value(obj_val.type == IRON_VAL_OBJ ? obj : NULL, field_address, iron_field_get_type(field), &value_val)) {
                    log_field_failure("Failed to store field", field_token, field,
                                      (value_val.type == IRON_VAL_OBJ || value_val.type == IRON_VAL_VALUETYPE) && value_val.value.obj
                                          ? iron_managed_reference_get_type(thread->exec_ctx->domain, value_val.value.obj)
                                          : NULL);
                    frame->ip = ip;
                    return IRON_INTERP_ERROR;
                }
            }
            break;
            
        /* ============================================================
         * Exception Handling Opcodes
         * ============================================================ */
        case IRON_CEE_THROW:
        {
            iron_stack_value_t ex_val;
            iron_exception_t *ex_obj;

            ex_val = iron_stack_pop(stack);
            ex_obj = (iron_exception_t *)ex_val.value.obj;

            if (!ex_obj) {
                iron_throw_null_reference(thread);
            } else {
                iron_throw(thread, ex_obj);
            }

            frame->ip = ip;
            return IRON_INTERP_EXCEPTION;
        }

        case IRON_CEE_RETHROW:
        {
            /* Raises the exception of the innermost catch handler executing in this frame; outside one it is invalid IL. */
            frame->ip = ip;
            if (!frame->active_catch) {
                return IRON_INTERP_ERROR;
            }
            thread->exception_state.current_exception = frame->active_catch->exception;
            thread->exception_state.is_rethrow = IRON_TRUE;
            return IRON_INTERP_EXCEPTION;
        }

        case IRON_CEE_LEAVE:
        case IRON_CEE_LEAVE_S:
        {
            iron_i32 offset;
            iron_u32 target;
            iron_u32 operand_size;
            iron_u32 leave_offset;
            iron_u32 finally_index;

            operand_size = opcode == IRON_CEE_LEAVE ? 4 : 1;
            if (ip > frame->code_size || operand_size > frame->code_size - ip) {
                IRON_ERROR_EXEC("Truncated leave operand");
                return IRON_INTERP_ERROR;
            }

            leave_offset = ip - 1;
            offset = opcode == IRON_CEE_LEAVE ? iron_read_i32_le(code + ip) : (iron_i32)(iron_i8)code[ip];
            ip += operand_size;
            if (!checked_instruction_target(ip, offset, frame->code_size, &target)) {
                IRON_ERROR_EXEC("leave target is outside the method body");
                return IRON_INTERP_ERROR;
            }

            stack->size = frame->stack_base;
            thread->exception_state.current_exception = NULL;
            iron_exec_end_catches(thread, target);

            if (frame->method && find_next_leave_finally(frame->method->body, leave_offset, target, 0, &finally_index)) {
                if (!iron_exec_enter_finally(thread, finally_index, leave_offset, target, NULL)) {
                    return iron_throw_out_of_memory(thread);
                }

                return IRON_INTERP_OK;
            }

            ip = target;
            break;
        }

        case IRON_CEE_ENDFINALLY:
        {
            iron_finally_continuation_t *continuation;
            const iron_exception_clause_t *clause;
            iron_exception_t *exception;
            iron_u32 finally_index;

            continuation = frame->finally_continuation;
            if (!continuation) {
                IRON_ERROR_EXEC("endfinally executed without an active finally or fault handler");
                return IRON_INTERP_ERROR;
            }

            clause = &frame->method->body->exceptions[continuation->handler_index];
            if (ip - 1 < clause->handler_offset || ip - 1 - clause->handler_offset >= clause->handler_length) {
                IRON_ERROR_EXEC("endfinally executed outside its active handler");
                return IRON_INTERP_ERROR;
            }

            stack->size = frame->stack_base;
            if (!continuation->exception && find_next_leave_finally(frame->method->body, continuation->leave_offset,
                                                                     continuation->leave_target, clause->try_length, &finally_index)) {
                continuation->handler_index = finally_index;
                frame->exception_handler_index = finally_index;
                ip = frame->method->body->exceptions[finally_index].handler_offset;
                break;
            }

            exception = continuation->exception;
            frame->finally_continuation = continuation->previous;
            if (!exception) {
                ip = continuation->leave_target;
            }

            iron_free(thread->exec_ctx->allocator, continuation, sizeof(*continuation));
            if (!frame->finally_continuation) {
                frame->flags &= ~IRON_FRAME_FINALLY;
            }

            thread->exception_state.current_exception = exception;
            if (exception) {
                frame->ip = ip;
                return IRON_INTERP_EXCEPTION;
            }

            break;
        }

        case IRON_CEE_ENDFILTER:
        {
            iron_exception_clause_t *clause;
            iron_stack_value_t exception_value;
            iron_stack_value_t filter_result;

            if ((frame->flags & IRON_FRAME_FILTER) == 0 || !frame->method || !frame->method->body ||
                frame->exception_handler_index >= frame->method->body->exception_count) {
                IRON_ERROR_EXEC("endfilter executed without an active exception filter");
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }
            if (stack->size <= frame->stack_base) {
                IRON_ERROR_EXEC("Exception filter completed without a result value");
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }

            filter_result = iron_stack_pop(stack);
            if (filter_result.type != IRON_VAL_I32) {
                IRON_ERROR_EXEC("Exception filter result must be an Int32 value");
                frame->ip = ip;
                return IRON_INTERP_ERROR;
            }

            clause = &frame->method->body->exceptions[frame->exception_handler_index];
            thread->eval_stack.size = frame->stack_base;
            if (frame->filter_exception) {
                thread->exception_state.current_exception = frame->filter_exception;
                frame->filter_exception = NULL;
            }
            frame->flags &= ~IRON_FRAME_FILTER;
            if (filter_result.value.i32 != 0) {
                if (!iron_exec_enter_catch(thread, clause, thread->exception_state.current_exception)) {
                    frame->ip = ip;
                    return iron_throw_out_of_memory(thread);
                }
                memset(&exception_value, 0, sizeof(exception_value));
                exception_value.type = IRON_VAL_OBJ;
                exception_value.value.obj = thread->exception_state.current_exception;
                iron_stack_push(stack, exception_value);
                frame->flags |= IRON_FRAME_EXCEPTION;
                ip = clause->handler_offset;
                break;
            }

            frame->flags |= IRON_FRAME_FILTER_REJECTED;
            frame->ip = ip;
            return IRON_INTERP_EXCEPTION;
        }

        default:
            opcode_info = iron_opcode_info(opcode);
            IRON_ERROR_EXEC("Unimplemented opcode: 0x%04X (%s) at IP=%u",
                           opcode,
                           opcode_info ? opcode_info->name : "unknown",
                           frame->ip);
            frame->ip = ip;
            return IRON_INTERP_ERROR;
    }
    
    /* A prefix applies to the one instruction after it (III.2). */
    if (frame->prefix_pending && !iron_opcode_is_prefix(opcode)) {
        frame->prefix_pending = IRON_FALSE;
        frame->unaligned_prefix = 0;
        frame->volatile_prefix = IRON_FALSE;
        frame->tail_prefix = IRON_FALSE;
        frame->readonly_prefix = IRON_FALSE;
        frame->flags &= ~(iron_u32)(IRON_FRAME_TAIL_CALL | IRON_FRAME_CONSTRAINED);
        frame->constrained_type = NULL;
    }

    frame->ip = ip;
    if (--budget != 0 && thread->owns_execution_lock) {
        goto next_instruction;
    }
    return IRON_INTERP_OK;
}

/* ============================================================================
 * Exception Throwing
 * ============================================================================ */

void iron_throw(iron_thread_context_t *thread, iron_exception_t *ex)
{
    if (!thread) return;
    thread->exception_state.current_exception = ex;
    thread->exception_state.throw_frame = thread->current_frame;
    thread->exception_state.throw_ip = thread->current_frame ? 
                                        thread->current_frame->ip : 0;
    thread->exception_state.is_rethrow = IRON_FALSE;
}

/* The instance constructor of type whose parameter_count parameters are all strings, the first named "message":
 * (message) for every runtime-raised exception, (message, detail) where the exception records a detail such as
 * TypeLoadException.TypeName. The name excludes constructors such as ArgumentNullException(paramName). */
static iron_runtime_method_t *find_string_constructor(iron_runtime_type_t *type, const iron_runtime_type_t *string_type, iron_u32 parameter_count)
{
    iron_u32 index;
    iron_u32 parameter;

    for (index = 0; index < type->method_count; index++) {
        iron_runtime_method_t *method = type->methods[index];

        if (!method || !method->name || strcmp(method->name, ".ctor") != 0 || (method->attrs & IRON_METHOD_STATIC) != 0 ||
            !IRON_RESULT_OK(iron_method_load_signature(method)) || method->param_count != parameter_count || !method->params ||
            !method->params[0] || !method->params[0]->name || strcmp(method->params[0]->name, "message") != 0) {
            continue;
        }
        for (parameter = 0; parameter < parameter_count && method->params[parameter] && method->params[parameter]->param_type == string_type; parameter++) {
        }
        if (parameter == parameter_count) {
            return method;
        }
    }
    return NULL;
}

/* The corlib exception type named type_name, or System.Exception when the corlib does not define it. */
static iron_runtime_type_t *named_exception_type(iron_exec_context_t *ctx, const char *type_name)
{
    iron_runtime_type_t *type;

    if (!ctx || !ctx->domain || !type_name) {
        return NULL;
    }
    type = iron_domain_find_type(ctx->domain, type_name);
    return type ? type : iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_EXCEPTION);
}

static iron_exception_t *create_managed_exception(iron_exec_context_t *ctx, iron_runtime_type_t *type, const char *message, const char *detail)
{
    iron_exception_t *exception;
    iron_gc_handle_t *root;
    iron_size payload_size;

    if (!ctx || !ctx->domain || !type) {
        return NULL;
    }

    payload_size = type->instance_size;
    exception = (iron_exception_t *)iron_gc_alloc_object(&ctx->gc, type, payload_size);
    if (!exception) {
        return NULL;
    }

    root = iron_gc_handle_alloc(&ctx->gc, exception, IRON_GC_HANDLE_NORMAL);
    if (message && root) {
        iron_runtime_method_t *constructor;
        void *managed_message;
        iron_gc_handle_t *message_root;
        void *managed_detail;

        constructor = detail ? find_string_constructor(type, iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_STRING), 2) : NULL;
        if (!constructor) {
            detail = NULL;
            constructor = find_string_constructor(type, iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_STRING), 1);
        }
        managed_message = iron_gc_alloc_string_utf8(ctx, message);
        message_root = managed_message ? iron_gc_handle_alloc(&ctx->gc, managed_message, IRON_GC_HANDLE_NORMAL) : NULL;
        managed_detail = detail && message_root ? iron_gc_alloc_string_utf8(ctx, detail) : NULL;
        if (constructor && managed_message && message_root && (!detail || managed_detail)) {
            iron_stack_value_t arguments[3];
            iron_stack_value_t result;

            /* The constructor runs as when managed code creates the exception (some keep their own message state). */
            memset(arguments, 0, sizeof(arguments));
            arguments[0].type = IRON_VAL_OBJ;
            arguments[0].value.obj = exception;
            arguments[1].type = IRON_VAL_OBJ;
            arguments[1].value.obj = managed_message;
            arguments[2].type = IRON_VAL_OBJ;
            arguments[2].value.obj = managed_detail;
            memset(&result, 0, sizeof(result));
            result.type = IRON_VAL_VOID;
            (void)iron_exec_method(ctx, constructor, arguments, detail ? 3 : 2, &result);
        } else if (managed_message) {
            iron_runtime_field_t *message_field;

            /* Without a (string) constructor, the corlib's layout decides where System.Exception._message lives. */
            message_field = iron_type_find_instance_field(type, "_message");
            if (message_field) {
                void **slot = (void **)((iron_u8 *)exception + message_field->offset);

                memcpy(slot, &managed_message, sizeof(managed_message));
                iron_gc_write_barrier(exception, slot, managed_message);
            }
        }
        if (message_root) {
            iron_gc_handle_free(&ctx->gc, message_root);
        }
    }
    if (root) {
        iron_gc_handle_free(&ctx->gc, root);
    }
    return exception;
}

iron_exception_t *iron_exec_wrap_type_initializer_failure(iron_thread_context_t *thread, iron_runtime_type_t *type)
{
    iron_exec_context_t *ctx;
    iron_runtime_type_t *wrapper_type;
    iron_runtime_method_t *constructor = NULL;
    iron_exception_t *inner;
    iron_exception_t *wrapper = NULL;
    iron_gc_handle_t *inner_root;
    iron_gc_handle_t *wrapper_root = NULL;
    iron_gc_handle_t *name_root = NULL;
    void *name;
    iron_u32 index;

    if (!thread || !thread->exec_ctx || !type || !thread->exception_state.current_exception) {
        return NULL;
    }
    ctx = thread->exec_ctx;
    wrapper_type = iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_TYPE_INITIALIZATION_EXCEPTION);
    for (index = 0; wrapper_type && index < wrapper_type->method_count && !constructor; index++) {
        iron_runtime_method_t *method = wrapper_type->methods[index];

        if (method && method->name && strcmp(method->name, ".ctor") == 0 && (method->attrs & IRON_METHOD_STATIC) == 0 &&
            IRON_RESULT_OK(iron_method_load_signature(method)) && method->param_count == 2 && method->params &&
            method->params[0] && iron_type_is_well_known(method->params[0]->param_type, IRON_WELL_KNOWN_STRING) &&
            method->params[1] && iron_type_is_well_known(method->params[1]->param_type, IRON_WELL_KNOWN_EXCEPTION)) {
            constructor = method;
        }
    }
    if (!constructor) {
        return NULL;
    }

    /* The inner exception, the wrapper and the name stay rooted while the wrapper's constructor runs and allocates. */
    inner = thread->exception_state.current_exception;
    inner_root = iron_gc_handle_alloc(&ctx->gc, inner, IRON_GC_HANDLE_NORMAL);
    thread->exception_state.current_exception = NULL;
    wrapper = inner_root ? (iron_exception_t *)iron_gc_alloc_object(&ctx->gc, wrapper_type, wrapper_type->instance_size) : NULL;
    wrapper_root = wrapper ? iron_gc_handle_alloc(&ctx->gc, wrapper, IRON_GC_HANDLE_NORMAL) : NULL;
    name = NULL;
    if (wrapper_root) {
        iron_string_builder_t type_name;
        char type_name_buffer[IRON_TYPE_NAME_BUFFER_SIZE];
        const iron_runtime_type_t *definition;

        /* TypeName is what .NET puts there: the TypeDef's namespace and name, so a generic instance gives its
         * definition's "NS.G`1" and a nested type its own name only ("Nested"; C# gives nested TypeDefs no namespace). */
        definition = type->generic_definition ? type->generic_definition : type;
        iron_sb_init_buffer(&type_name, ctx->allocator, type_name_buffer, sizeof(type_name_buffer));
        if (!definition->declaring_type && definition->namespace_ && definition->namespace_[0] != '\0') {
            iron_sb_append_cstr(&type_name, definition->namespace_);
            iron_sb_append_char(&type_name, '.');
        }
        iron_sb_append_cstr(&type_name, definition->name ? definition->name : "");
        name = type_name.failed ? NULL : iron_gc_alloc_string_utf8(ctx, type_name.data);
        iron_sb_destroy(&type_name);
    }
    name_root = name ? iron_gc_handle_alloc(&ctx->gc, name, IRON_GC_HANDLE_NORMAL) : NULL;
    if (name_root) {
        iron_stack_value_t arguments[3];
        iron_stack_value_t result;

        memset(arguments, 0, sizeof(arguments));
        arguments[0].type = IRON_VAL_OBJ;
        arguments[0].value.obj = wrapper;
        arguments[1].type = IRON_VAL_OBJ;
        arguments[1].value.obj = name;
        arguments[2].type = IRON_VAL_OBJ;
        arguments[2].value.obj = inner;
        memset(&result, 0, sizeof(result));
        result.type = IRON_VAL_VOID;
        if (!IRON_RESULT_OK(iron_exec_method(ctx, constructor, arguments, 3, &result))) {
            wrapper = NULL;
        }
    } else {
        wrapper = NULL;
    }
    if (!wrapper) {
        thread->exception_state.current_exception = inner;
    }
    if (name_root) {
        iron_gc_handle_free(&ctx->gc, name_root);
    }
    if (wrapper_root) {
        iron_gc_handle_free(&ctx->gc, wrapper_root);
    }
    if (inner_root) {
        iron_gc_handle_free(&ctx->gc, inner_root);
    }
    return wrapper;
}

static iron_bool throw_new_exception(iron_thread_context_t *thread, iron_runtime_type_t *type, const char *message, const char *detail)
{
    iron_exception_t *exception;

    exception = thread ? create_managed_exception(thread->exec_ctx, type, message, detail) : NULL;
    if (!exception) {
        return IRON_FALSE;
    }
    iron_throw(thread, exception);
    return IRON_TRUE;
}

iron_bool iron_throw_new(iron_thread_context_t *thread, const char *type_name, const char *message)
{
    return thread && throw_new_exception(thread, named_exception_type(thread->exec_ctx, type_name), message, NULL);
}

iron_bool iron_throw_new_type(iron_thread_context_t *thread, iron_runtime_type_t *type, const char *message)
{
    return throw_new_exception(thread, type, message, NULL);
}

/* Writes "Namespace.Type.Member", "Namespace.Type" or the member name for a token of the current method's assembly. */
static void describe_token(iron_assembly_t *assembly, iron_token_t token, char *text, iron_size size)
{
    const iron_metadata_t *metadata;
    const char *namespace_;
    const char *type_name;
    const char *member_name;
    iron_token_t parent;

    snprintf(text, size, "token 0x%08X", token);
    if (!assembly) {
        return;
    }
    metadata = &assembly->metadata;
    namespace_ = NULL;
    type_name = NULL;
    member_name = NULL;
    switch (IRON_TOKEN_TABLE(token)) {
        case IRON_TABLE_MEMBER_REF: {
            iron_member_ref_row_t row;

            if (!IRON_RESULT_OK(iron_metadata_read_row(metadata, token, &row))) {
                return;
            }
            member_name = iron_metadata_get_string(metadata, row.name);
            parent = iron_metadata_decode_coded(metadata, IRON_CODED_MEMBER_REF_PARENT, row.class_);
            if (!IRON_RESULT_OK(iron_metadata_get_type_name(metadata, parent, &namespace_, &type_name))) {
                type_name = NULL;
            }
            break;
        }
        case IRON_TABLE_METHOD_DEF: {
            iron_method_def_row_t row;

            if (IRON_RESULT_OK(iron_metadata_read_row(metadata, token, &row))) {
                member_name = iron_metadata_get_string(metadata, row.name);
            }
            break;
        }
        case IRON_TABLE_FIELD: {
            iron_field_row_t row;

            if (IRON_RESULT_OK(iron_metadata_read_row(metadata, token, &row))) {
                member_name = iron_metadata_get_string(metadata, row.name);
            }
            break;
        }
        case IRON_TABLE_TYPE_DEF:
        case IRON_TABLE_TYPE_REF:
            if (!IRON_RESULT_OK(iron_metadata_get_type_name(metadata, token, &namespace_, &type_name))) {
                type_name = NULL;
            }
            break;
        default:
            return;
    }

    if (type_name && member_name) {
        snprintf(text, size, "%s%s%s.%s", namespace_ && namespace_[0] ? namespace_ : "", namespace_ && namespace_[0] ? "." : "", type_name, member_name);
    } else if (type_name) {
        snprintf(text, size, "%s%s%s", namespace_ && namespace_[0] ? namespace_ : "", namespace_ && namespace_[0] ? "." : "", type_name);
    } else if (member_name) {
        snprintf(text, size, "%s", member_name);
    }
}

iron_interp_result_t iron_throw_out_of_memory(iron_thread_context_t *thread)
{
    if (thread && thread->exec_ctx) {
        thread->exec_ctx->gc.allocation_failed = IRON_FALSE;
    }
    return iron_throw_new(thread, "System.OutOfMemoryException", "Exception of type 'System.OutOfMemoryException' was thrown.") ? IRON_INTERP_EXCEPTION
                                                                                                                                     : IRON_INTERP_ERROR;
}

/* A token that does not resolve is reported the way .NET does when it binds code: MissingMethodException,
 * MissingFieldException or TypeLoadException, naming the member (without its signature). */
static iron_interp_result_t throw_unresolved_token(iron_thread_context_t *thread, iron_token_t token)
{
    iron_assembly_t *assembly;
    const char *exception_type;
    const char *lead;
    char name[IRON_INTERNAL_CALL_KEY_SIZE];
    char message[IRON_INTERNAL_CALL_KEY_SIZE + 64];

    assembly = thread && thread->current_frame && thread->current_frame->method && thread->current_frame->method->declaring_type &&
               thread->current_frame->method->declaring_type->module ? thread->current_frame->method->declaring_type->module->assembly : NULL;
    describe_token(assembly, token, name, sizeof(name));

    exception_type = "System.MissingMethodException";
    lead = "Method not found:";
    switch (IRON_TOKEN_TABLE(token)) {
        case IRON_TABLE_FIELD:
            exception_type = "System.MissingFieldException";
            lead = "Field not found:";
            break;
        case IRON_TABLE_MEMBER_REF: {
            iron_member_ref_row_t row;
            const iron_u8 *signature;
            iron_u32 signature_size;
            iron_token_t parent;

            if (!assembly || !IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, token, &row))) {
                break;
            }
            /* A member of a TypeSpec the loader refuses is reported as that type's TypeLoadException. */
            parent = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_MEMBER_REF_PARENT, row.class_);
            if (IRON_TOKEN_TABLE(parent) == IRON_TABLE_TYPE_SPEC && !resolve_type_spec(thread, assembly, parent)) {
                describe_token(assembly, parent, name, sizeof(name));
                exception_type = "System.TypeLoadException";
                lead = "Could not load type";
                break;
            }
            /* ECMA-335 II.23.2.4: a field signature starts with FIELD (0x06). */
            if (IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, row.signature, &signature, &signature_size)) && signature_size > 0 &&
                signature[0] == IRON_CALL_FIELD) {
                exception_type = "System.MissingFieldException";
                lead = "Field not found:";
            }
            break;
        }
        case IRON_TABLE_TYPE_DEF:
        case IRON_TABLE_TYPE_REF:
        case IRON_TABLE_TYPE_SPEC:
            exception_type = "System.TypeLoadException";
            lead = "Could not load type";
            break;
        default:
            break;
    }

    snprintf(message, sizeof(message), "%s '%s'.", lead, name);
    IRON_ERROR_EXEC("Cannot resolve token 0x%08X: %s", token, message);
    /* A TypeLoadException also records the type name (its (message, typeName) constructor sets TypeName). */
    return throw_new_exception(thread, named_exception_type(thread->exec_ctx, exception_type), message,
                               strcmp(exception_type, "System.TypeLoadException") == 0 ? name : NULL)
               ? IRON_INTERP_EXCEPTION
               : IRON_INTERP_ERROR;
}

void iron_throw_null_reference(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.NullReferenceException"), "Object reference not set to an instance of an object.", NULL));
}

void iron_throw_index_out_of_range(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.IndexOutOfRangeException"), "Index was outside the bounds of the array.", NULL));
}

void iron_throw_cast_failure(iron_thread_context_t *thread, const iron_runtime_type_t *source, const iron_runtime_type_t *target)
{
    iron_string_builder_t message;
    char buffer[IRON_TYPE_NAME_BUFFER_SIZE];

    if (!thread || !thread->exec_ctx || !source || !target) {
        iron_throw_invalid_cast(thread);
        return;
    }
    iron_sb_init_buffer(&message, thread->exec_ctx->allocator, buffer, sizeof(buffer));
    iron_sb_append_cstr(&message, "Unable to cast object of type '");
    iron_type_append_name(&message, source, IRON_TYPE_NAME_CAST);
    iron_sb_append_cstr(&message, "' to type '");
    iron_type_append_name(&message, target, IRON_TYPE_NAME_CAST);
    iron_sb_append_cstr(&message, "'.");
    if (message.failed) {
        iron_sb_destroy(&message);
        iron_throw_invalid_cast(thread);
        return;
    }
    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.InvalidCastException"), message.data, NULL));
    iron_sb_destroy(&message);
}

void iron_throw_invalid_cast(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.InvalidCastException"), "Specified cast is not valid.", NULL));
}

void iron_throw_overflow(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.OverflowException"), "Arithmetic operation resulted in an overflow.", NULL));
}

void iron_throw_arithmetic(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.ArithmeticException"), "Floating-point value is not finite.", NULL));
}

void iron_throw_divide_by_zero(iron_thread_context_t *thread)
{
    if (!thread || !thread->exec_ctx) {
        iron_throw(thread, NULL);
        return;
    }

    iron_throw(thread, create_managed_exception(thread->exec_ctx, named_exception_type(thread->exec_ctx, "System.DivideByZeroException"), "Attempted to divide by zero.", NULL));
}

/* Runtime error codes that managed code observes as exceptions, with the message .NET uses when the runtime's own
 * description is not that message (NULL keeps the runtime's). Codes absent here are failures of the runtime itself. */
static const struct {
    iron_error_t error;
    const char *exception_type;
    const char *message;
} g_error_exceptions[] = {
    { IRON_ERR_NULL_REFERENCE, "System.NullReferenceException", NULL },
    { IRON_ERR_INDEX_OUT_OF_RANGE, "System.IndexOutOfRangeException", NULL },
    { IRON_ERR_INVALID_CAST, "System.InvalidCastException", NULL },
    { IRON_ERR_ARRAY_RANK, "System.RankException", NULL },
    { IRON_ERR_DIVIDE_BY_ZERO, "System.DivideByZeroException", NULL },
    { IRON_ERR_ARITHMETIC_OVERFLOW, "System.OverflowException", NULL },
    { IRON_ERR_BUFFER_OVERFLOW, "System.OverflowException", NULL },
    { IRON_ERR_OUT_OF_MEMORY, "System.OutOfMemoryException", NULL },
    /* Thread.Start when the native thread cannot be created: CoreCLR throws OutOfMemoryException (comsynchronizable.cpp,
     * CreateNewThread). */
    { IRON_ERR_THREAD_CREATE, "System.OutOfMemoryException", "Exception of type 'System.OutOfMemoryException' was thrown." },
    { IRON_ERR_INVALID_ARGUMENT, "System.ArgumentException", NULL },
    { IRON_ERR_INVALID_GENERIC_ARGS, "System.ArgumentException", NULL },
    { IRON_ERR_CONSTRAINT_VIOLATION, "System.ArgumentException", NULL },
    { IRON_ERR_ARGUMENT_NULL, "System.ArgumentNullException", NULL },
    { IRON_ERR_ARGUMENT_OUT_OF_RANGE, "System.ArgumentOutOfRangeException", NULL },
    { IRON_ERR_INVALID_STATE, "System.InvalidOperationException", NULL },
    { IRON_ERR_NOT_IMPLEMENTED, "System.NotImplementedException", NULL },
    { IRON_ERR_TYPE_NOT_FOUND, "System.TypeLoadException", NULL },
    { IRON_ERR_INVALID_TYPE, "System.TypeLoadException", NULL },
    { IRON_ERR_METHOD_NOT_FOUND, "System.MissingMethodException", NULL },
    { IRON_ERR_FIELD_NOT_FOUND, "System.MissingFieldException", NULL },
    { IRON_ERR_INVALID_PROGRAM, "System.InvalidProgramException", NULL },
    { IRON_ERR_INVALID_OPCODE, "System.InvalidProgramException", NULL },
    { IRON_ERR_STACK_UNDERFLOW, "System.InvalidProgramException", NULL },
    { IRON_ERR_MUTEX_ERROR, "System.Threading.SynchronizationLockException", "Object synchronization method was called from an unsynchronized block of code." },
    { IRON_ERR_INVALID_METADATA, "System.BadImageFormatException", NULL },
    { IRON_ERR_INVALID_SIGNATURE, "System.BadImageFormatException", NULL },
    { IRON_ERR_INVALID_TOKEN, "System.BadImageFormatException", NULL },
    { IRON_ERR_INVALID_BLOB, "System.BadImageFormatException", NULL },
};

static iron_result_t convert_managed_call_error(iron_thread_context_t *thread, iron_result_t result)
{
    const char *exception_type;
    const char *message;
    iron_size index;

    if (IRON_RESULT_OK(result) || result.error == IRON_ERR_EXCEPTION) {
        return result;
    }

    exception_type = NULL;
    message = result.message ? result.message : iron_error_str(result.error);
    for (index = 0; index < sizeof(g_error_exceptions) / sizeof(g_error_exceptions[0]); index++) {
        if (g_error_exceptions[index].error == result.error) {
            exception_type = g_error_exceptions[index].exception_type;
            if (g_error_exceptions[index].message) {
                message = g_error_exceptions[index].message;
            }
            break;
        }
    }
    if (!exception_type || !iron_throw_new(thread, exception_type, message)) {
        return result;
    }
    return IRON_ERROR(IRON_ERR_EXCEPTION, "Managed call threw an exception");
}

/* ============================================================================
 * Exception Handler Lookup
 * ============================================================================ */

static iron_bool exception_matches_catch(iron_stack_frame_t *frame, iron_exception_t *exception, iron_token_t catch_type_token)
{
    iron_runtime_type_t *catch_type;
    iron_runtime_type_t *exception_type;

    if (!frame || !frame->method || !frame->method->declaring_type || !frame->method->declaring_type->module || !exception) {
        return IRON_FALSE;
    }

    catch_type = iron_type_resolve_token(frame->method->declaring_type->module, catch_type_token);
    if (!catch_type) {
        IRON_ERROR_EXEC("Cannot resolve exception handler type token 0x%08X", catch_type_token);
        return IRON_FALSE;
    }

    exception_type = iron_gc_get_type(exception);
    return exception_type && iron_type_is_assignable_to(exception_type, catch_type);
}

iron_bool iron_find_exception_handler(iron_thread_context_t *thread,
                                      iron_exception_t *ex,
                                      iron_stack_frame_t **out_frame,
                                      iron_u32 *out_handler_index)
{
    iron_stack_frame_t *frame;

    if (!thread || !out_frame || !out_handler_index) {
        return IRON_FALSE;
    }

    /* Walk up the call stack looking for a handler */
    for (frame = thread->current_frame; frame != NULL; frame = frame->prev) {
        iron_method_body_t *body;
        iron_u32 best_handler_index;
        iron_u32 best_try_length;
        iron_u32 throw_ip;
        iron_u32 i;
        iron_bool resume_after_filter;

        if (!frame->method || !frame->method->body) {
            continue;
        }

        body = frame->method->body;
        throw_ip = frame->ip;
        best_handler_index = UINT32_MAX;
        best_try_length = UINT32_MAX;
        resume_after_filter = (frame->flags & IRON_FRAME_FILTER_REJECTED) != 0;

        /* Select the innermost applicable protected region. Metadata keeps
         * sibling catches in source order, so equal-sized regions retain the
         * first matching clause. */
        for (i = 0; i < body->exception_count; i++) {
            iron_exception_clause_t *clause = &body->exceptions[i];
            iron_u32 clause_kind;
            iron_u32 try_end;
            iron_bool handles_exception;

            if (clause->try_length > UINT32_MAX - clause->try_offset) {
                continue;
            }
            try_end = clause->try_offset + clause->try_length;

            /* Check if the throw IP is within this try block */
            if (throw_ip < clause->try_offset || throw_ip >= try_end) {
                continue;
            }
            if (resume_after_filter &&
                (clause->try_length < frame->exception_filter_try_length ||
                 (clause->try_length == frame->exception_filter_try_length && i <= frame->exception_handler_index))) {
                continue;
            }

            clause_kind = clause->flags & (IRON_EX_CLAUSE_FILTER | IRON_EX_CLAUSE_FINALLY | IRON_EX_CLAUSE_FAULT);
            handles_exception = IRON_FALSE;
            if (clause_kind == IRON_EX_CLAUSE_EXCEPTION) {
                handles_exception = exception_matches_catch(frame, ex, clause->u.class_token);
            } else if (clause_kind == IRON_EX_CLAUSE_FILTER || clause_kind == IRON_EX_CLAUSE_FINALLY || clause_kind == IRON_EX_CLAUSE_FAULT) {
                handles_exception = IRON_TRUE;
            }

            if (handles_exception &&
                (clause->try_length < best_try_length || (clause->try_length == best_try_length && i < best_handler_index))) {
                best_handler_index = i;
                best_try_length = clause->try_length;
            }
        }

        if (best_handler_index != UINT32_MAX) {
            *out_frame = frame;
            *out_handler_index = best_handler_index;
            return IRON_TRUE;
        }
    }

    return IRON_FALSE;
}

/* ============================================================================
 * Entry Point Execution
 * ============================================================================ */

iron_result_t iron_exec_entry_point(iron_exec_context_t *ctx,
                                    iron_runtime_method_t *entry_point,
                                    const char **args,
                                    int argc,
                                    int *exit_code)
{
    iron_stack_value_t method_args[2];
    iron_stack_value_t ret_val;
    iron_result_t result;
    
    if (!ctx || !entry_point) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid context or entry point");
    }

    ctx->entry_assembly = entry_point->declaring_type && entry_point->declaring_type->module ? entry_point->declaring_type->module->assembly : NULL;
    
    if (exit_code) {
        *exit_code = 0;
    }
    
    memset(&method_args[0], 0, sizeof(method_args));
    memset(&ret_val, 0, sizeof(ret_val));
    
    /* Check if Main takes string[] args */
    if (entry_point->param_count > 0) {
        /* Create string[] array from args */
        void *string_array = NULL;
        iron_runtime_type_t *string_type;

        string_type = iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_STRING);
        if (!string_type) {
            return IRON_ERROR(IRON_ERR_TYPE_NOT_FOUND, "System.String is not loaded");
        }
        
        if (args && argc > 0) {
            string_array = iron_gc_alloc_array(ctx, string_type, (iron_u32)argc);
            
            if (string_array) {
                int i;
                void **str_ptrs;
                iron_gc_handle_t *array_handle;

                /* Each string allocation can collect; the array is in no frame yet. */
                array_handle = iron_gc_handle_alloc(&ctx->gc, string_array, IRON_GC_HANDLE_NORMAL);
                if (!array_handle) {
                    return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to root the entry-point argument array");
                }
                str_ptrs = (void **)iron_array_get_data(string_array);
                
                /* Create string objects for each argument */
                for (i = 0; i < argc; i++) {
                    if (args[i]) {
                        void *str_obj;

                        str_obj = iron_gc_alloc_string_utf8(ctx, args[i]);

                        if (!str_obj) {
                            iron_gc_handle_free(&ctx->gc, array_handle);
                            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate entry-point argument");
                        }

                        str_ptrs[i] = str_obj;
                        iron_gc_write_barrier(string_array, &str_ptrs[i], str_obj);
                    } else {
                        str_ptrs[i] = NULL;
                    }
                }
                iron_gc_handle_free(&ctx->gc, array_handle);
            }
        } else {
            /* Create empty string array */
            string_array = iron_gc_alloc_array(ctx, string_type, 0);
        }

        if (!string_array) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate entry-point argument array");
        }

        method_args[0].type = IRON_VAL_OBJ;
        method_args[0].value.obj = string_array;

        result = iron_exec_method(ctx, entry_point, method_args, 1, &ret_val);
    } else {
        /* Main() with no args */
        result = iron_exec_method(ctx, entry_point, NULL, 0, &ret_val);
    }

    if (result.error == IRON_ERR_EXCEPTION) {
        iron_thread_context_t *thread;

        thread = iron_exec_get_current_thread(ctx);
        if (thread && thread->exception_state.current_exception) {
            iron_exec_fail_unhandled(thread, thread->exception_state.current_exception);
        }
    }

    if (IRON_RESULT_OK(result)) {
        /* Check if Main returns int */
        if (ret_val.type == IRON_VAL_I32 && exit_code) {
            *exit_code = ret_val.value.i32;
        }
    }

    return result;
}

/* ============================================================================
 * Method Resolution and Calling Helpers
 * ============================================================================ */

/* Get parameter count from method signature blob */
static iron_u32 get_method_param_count_from_sig(const iron_u8 *sig_data, iron_u32 sig_size)
{
    iron_sig_reader_t reader;
    iron_call_conv_t calling_convention;
    iron_u32 generic_param_count;
    iron_u32 param_count;

    if (!sig_data || sig_size == 0) {
        return 0;
    }

    iron_sig_init(&reader, sig_data, sig_size);
    if (!IRON_RESULT_OK(iron_sig_read_method_header(&reader, &calling_convention, &generic_param_count, &param_count))) {
        return 0;
    }

    (void)calling_convention;
    (void)generic_param_count;
    return param_count;
}

static iron_bool signature_append_text(char *output, iron_u32 output_size, iron_u32 *written, const char *text)
{
    if (!output || !written || !text || output_size == 0) {
        return IRON_FALSE;
    }

    while (*text) {
        if (*written >= output_size - 1) {
            output[output_size - 1] = '\0';
            return IRON_FALSE;
        }
        output[(*written)++] = *text++;
    }
    output[*written] = '\0';
    return IRON_TRUE;
}

static iron_bool signature_append_type(const iron_metadata_t *metadata,
                                       iron_sig_reader_t *reader,
                                       char *output,
                                       iron_u32 output_size,
                                       iron_u32 *written,
                                       iron_u32 depth)
{
    iron_element_type_t element_type;
    const char *managed_name;
    iron_result_t parse_result;

    if (depth >= IRON_SIGNATURE_MAX_DEPTH || !reader) {
        return IRON_FALSE;
    }

    parse_result = iron_sig_read_element_type(reader, &element_type);
    if (!IRON_RESULT_OK(parse_result)) {
        return IRON_FALSE;
    }

    if (element_type == IRON_TYPE_CMOD_OPT || element_type == IRON_TYPE_CMOD_REQD) {
        iron_token_t modifier_token;

        if (!IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reader, &modifier_token))) {
            return IRON_FALSE;
        }
        return signature_append_type(metadata, reader, output, output_size, written, depth + 1);
    }

    if (element_type == IRON_TYPE_PINNED || element_type == IRON_TYPE_SENTINEL) {
        return signature_append_type(metadata, reader, output, output_size, written, depth + 1);
    }

    managed_name = iron_element_type_managed_name(element_type);
    if (managed_name) {
        return signature_append_text(output, output_size, written, managed_name);
    }

    switch (element_type) {
        case IRON_TYPE_CLASS:
        case IRON_TYPE_VALUETYPE: {
            iron_token_t token;
            const char *namespace_name;
            const char *type_name;

            if (!IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reader, &token)) ||
                !IRON_RESULT_OK(iron_metadata_get_type_name(metadata, token, &namespace_name, &type_name))) {
                return IRON_FALSE;
            }
            if (namespace_name && namespace_name[0] &&
                (!signature_append_text(output, output_size, written, namespace_name) || !signature_append_text(output, output_size, written, "."))) {
                return IRON_FALSE;
            }
            return signature_append_text(output, output_size, written, type_name);
        }
        case IRON_TYPE_PTR:
            return signature_append_type(metadata, reader, output, output_size, written, depth + 1) &&
                   signature_append_text(output, output_size, written, "*");
        case IRON_TYPE_BYREF:
            return signature_append_type(metadata, reader, output, output_size, written, depth + 1) &&
                   signature_append_text(output, output_size, written, "&");
        case IRON_TYPE_SZARRAY:
            return signature_append_type(metadata, reader, output, output_size, written, depth + 1) &&
                   signature_append_text(output, output_size, written, "[]");
        case IRON_TYPE_VAR:
        case IRON_TYPE_MVAR: {
            iron_u32 generic_index;
            char generic_name[32];

            if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &generic_index))) {
                return IRON_FALSE;
            }
            snprintf(generic_name, sizeof(generic_name), element_type == IRON_TYPE_VAR ? "!%u" : "!!%u", generic_index);
            return signature_append_text(output, output_size, written, generic_name);
        }
        case IRON_TYPE_GENERICINST: {
            iron_element_type_t definition_kind;
            iron_token_t definition_token;
            const char *namespace_name;
            const char *type_name;
            iron_u32 argument_count;
            iron_u32 argument_index;

            if (!IRON_RESULT_OK(iron_sig_read_element_type(reader, &definition_kind)) ||
                (definition_kind != IRON_TYPE_CLASS && definition_kind != IRON_TYPE_VALUETYPE) ||
                !IRON_RESULT_OK(iron_sig_read_type_def_or_ref(reader, &definition_token)) ||
                !IRON_RESULT_OK(iron_metadata_get_type_name(metadata, definition_token, &namespace_name, &type_name)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &argument_count))) {
                return IRON_FALSE;
            }
            if (namespace_name && namespace_name[0] &&
                (!signature_append_text(output, output_size, written, namespace_name) || !signature_append_text(output, output_size, written, "."))) {
                return IRON_FALSE;
            }
            if (!signature_append_text(output, output_size, written, type_name) || !signature_append_text(output, output_size, written, "<")) {
                return IRON_FALSE;
            }
            for (argument_index = 0; argument_index < argument_count; argument_index++) {
                if ((argument_index > 0 && !signature_append_text(output, output_size, written, ",")) ||
                    !signature_append_type(metadata, reader, output, output_size, written, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return signature_append_text(output, output_size, written, ">");
        }
        case IRON_TYPE_ARRAY: {
            iron_u32 rank;
            iron_u32 size_count;
            iron_u32 bound_count;
            iron_u32 index;

            if (!signature_append_type(metadata, reader, output, output_size, written, depth + 1) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &rank)) ||
                !IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &size_count))) {
                return IRON_FALSE;
            }
            for (index = 0; index < size_count; index++) {
                iron_u32 size;

                if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &size))) {
                    return IRON_FALSE;
                }
            }
            if (!IRON_RESULT_OK(iron_sig_read_compressed_u32(reader, &bound_count))) {
                return IRON_FALSE;
            }
            for (index = 0; index < bound_count; index++) {
                iron_i32 bound;

                if (!IRON_RESULT_OK(iron_sig_read_compressed_i32(reader, &bound))) {
                    return IRON_FALSE;
                }
            }
            if (!signature_append_text(output, output_size, written, "[")) {
                return IRON_FALSE;
            }
            for (index = 1; index < rank; index++) {
                if (!signature_append_text(output, output_size, written, ",")) {
                    return IRON_FALSE;
                }
            }
            return signature_append_text(output, output_size, written, "]");
        }
        case IRON_TYPE_FNPTR: {
            iron_call_conv_t calling_convention;
            iron_u32 generic_param_count;
            iron_u32 parameter_count;
            iron_u32 parameter_index;

            if (!IRON_RESULT_OK(iron_sig_read_method_header(reader, &calling_convention, &generic_param_count, &parameter_count)) ||
                !signature_append_text(output, output_size, written, "method(") ||
                !signature_append_type(metadata, reader, output, output_size, written, depth + 1)) {
                return IRON_FALSE;
            }
            (void)calling_convention;
            (void)generic_param_count;
            for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
                if (!signature_append_text(output, output_size, written, ",") ||
                    !signature_append_type(metadata, reader, output, output_size, written, depth + 1)) {
                    return IRON_FALSE;
                }
            }
            return signature_append_text(output, output_size, written, ")");
        }
        default:
            return IRON_FALSE;
    }
}

/* Writes the parameter list of an ECMA-335 method signature in internal-call key form; IRON_FALSE when it cannot be decoded or does not fit. */
static iron_bool build_signature_string_with_metadata(const iron_metadata_t *metadata,
                                                     const iron_u8 *signature_data,
                                                     iron_u32 signature_size,
                                                     char *output,
                                                     iron_u32 output_size)
{
    iron_sig_reader_t reader;
    iron_call_conv_t calling_convention;
    iron_u32 generic_param_count;
    iron_u32 parameter_count;
    iron_u32 parameter_index;
    iron_u32 written;
    char return_type[384];
    iron_u32 return_written;

    if (!output || output_size == 0) {
        return IRON_FALSE;
    }
    output[0] = '\0';
    if (!metadata || !signature_data || signature_size == 0) {
        return IRON_FALSE;
    }

    iron_sig_init(&reader, signature_data, signature_size);
    if (!IRON_RESULT_OK(iron_sig_read_method_header(&reader, &calling_convention, &generic_param_count, &parameter_count))) {
        return IRON_FALSE;
    }
    (void)calling_convention;
    (void)generic_param_count;

    return_written = 0;
    return_type[0] = '\0';
    if (!signature_append_type(metadata, &reader, return_type, sizeof(return_type), &return_written, 0)) {
        return IRON_FALSE;
    }

    written = 0;
    for (parameter_index = 0; parameter_index < parameter_count; parameter_index++) {
        if ((parameter_index > 0 && !signature_append_text(output, output_size, &written, ",")) ||
            !signature_append_type(metadata, &reader, output, output_size, &written, 0)) {
            output[0] = '\0';
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* Internal calls are registered as "Namespace.Type::Method(ParamType,...)"; IRON_FALSE when the key does not fit. */
static iron_bool format_internal_call_key(char *key, iron_size key_size, const char *namespace_, const char *type_name, const char *method_name, const char *signature)
{
    int written;

    if (namespace_ && namespace_[0]) {
        written = snprintf(key, key_size, "%s.%s::%s(%s)", namespace_, type_name, method_name, signature);
    } else {
        written = snprintf(key, key_size, "%s::%s(%s)", type_name, method_name, signature);
    }
    return written >= 0 && (iron_size)written < key_size;
}

/* Resolve a method token (MethodDef or MemberRef) to a runtime method */
static iron_result_t resolve_method_token_uncached(iron_thread_context_t *thread,
                                                   iron_u32 token,
                                                   iron_runtime_method_t **out_method,
                                                   iron_assembly_t **out_assembly)
{
    iron_exec_context_t *ctx;
    iron_assembly_t *assembly = NULL;
    iron_u32 table_id;
    iron_u32 row_index;
    
    if (!thread || !out_method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    ctx = thread->exec_ctx;
    *out_method = NULL;
    if (out_assembly) *out_assembly = NULL;
    
    table_id = (token >> 24) & 0xFF;
    row_index = token & 0x00FFFFFF;
    
    if (row_index == 0) {
        return IRON_ERROR(IRON_ERR_INVALID_TOKEN, "Invalid method token");
    }
    
    /* Find the assembly containing this method */
    if (thread->current_frame && thread->current_frame->method &&
        thread->current_frame->method->declaring_type &&
        thread->current_frame->method->declaring_type->module) {
        assembly = thread->current_frame->method->declaring_type->module->assembly;
    }
    
    if (!assembly && ctx->domain && ctx->domain->assembly_count > 0) {
        /* Use the last loaded assembly (usually the main exe) */
        assembly = ctx->domain->assemblies[ctx->domain->assembly_count - 1];
    }
    
    if (!assembly) {
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "No assembly context");
    }
    
    if (out_assembly) *out_assembly = assembly;
    
    if (table_id == IRON_TABLE_METHOD_DEF) {
        /* Direct method reference in same assembly */
        *out_method = iron_resolve_method_token(assembly, token);
        if (*out_method) {
            return IRON_SUCCESS;
        }
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "Method not found");
    }
    else if (table_id == IRON_TABLE_METHOD_SPEC) {
        iron_method_spec_row_t method_spec;
        iron_result_t res;
        iron_u32 base_method_token;
        iron_u32 base_table;
        iron_runtime_method_t *base_method = NULL;
        const iron_u8 *inst_data;
        iron_u32 inst_size;
        iron_sig_reader_t reader;
        iron_u32 generic_arg_count;
        iron_runtime_type_t **generic_args;
        iron_u32 generic_index;

        if (row_index > iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_SPEC)) {
            return IRON_ERROR(IRON_ERR_INVALID_TOKEN, "MethodSpec token is outside the metadata table");
        }

        res = iron_metadata_read_row(&assembly->metadata, token, &method_spec);
        if (!IRON_RESULT_OK(res)) {
            return res;
        }
        
        /* Decode the base method (MethodDefOrRef coded index) */
        base_method_token = iron_metadata_decode_coded(&assembly->metadata,
                                                        IRON_CODED_METHOD_DEF_OR_REF,
                                                        method_spec.method);
        base_table = (base_method_token >> 24) & 0xFF;

        if (base_table == IRON_TABLE_METHOD_DEF) {
            base_method = iron_resolve_method_token(assembly, base_method_token);
        } else if (base_table == IRON_TABLE_MEMBER_REF) {
            res = resolve_method_token(thread, base_method_token, &base_method, out_assembly);
            if (!IRON_RESULT_OK(res)) {
                return res;
            }
        }

        if (!base_method) {
            return IRON_ERROR(IRON_ERR_NOT_FOUND, "MethodSpec base method not found");
        }

        res = iron_metadata_get_blob(&assembly->metadata, method_spec.instantiation, &inst_data, &inst_size);
        if (!IRON_RESULT_OK(res) || inst_size < 2 || inst_data[0] != IRON_CALL_GENERIC_INST) {
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invalid MethodSpec instantiation signature");
        }

        iron_sig_init(&reader, inst_data, inst_size);
        reader.pos = 1;
        res = iron_sig_read_compressed_u32(&reader, &generic_arg_count);
        if (!IRON_RESULT_OK(res) || generic_arg_count == 0) {
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "MethodSpec has no generic arguments");
        }

        generic_args = (iron_runtime_type_t **)iron_alloc(ctx->allocator, generic_arg_count * sizeof(iron_runtime_type_t *));
        if (!generic_args) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate MethodSpec arguments");
        }

        for (generic_index = 0; generic_index < generic_arg_count; generic_index++) {
            generic_args[generic_index] = resolve_type_signature(thread, assembly, &reader);
            if (!generic_args[generic_index]) {
                iron_free(ctx->allocator, generic_args, generic_arg_count * sizeof(iron_runtime_type_t *));
                return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot resolve a MethodSpec generic argument");
            }

        }

        IRON_DEBUG_EXEC("MethodSpec: token=0x%08X base=0x%08X gen_args=%u", token, base_method_token, generic_arg_count);
        *out_method = iron_method_make_generic(assembly->domain, base_method, generic_args, generic_arg_count);
        iron_free(ctx->allocator, generic_args, generic_arg_count * sizeof(iron_runtime_type_t *));
        if (!*out_method) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to instantiate generic method");
        }

        return IRON_SUCCESS;
    }
    else if (table_id == IRON_TABLE_MEMBER_REF) {
        /* Cross-assembly method reference */
        iron_member_ref_row_t member_ref;
        iron_runtime_method_t *resolved_definition;
        iron_result_t res;
        const char *method_name;
        const char *type_name = NULL;
        const char *type_namespace = NULL;
        iron_u32 class_token;
        iron_u32 class_table;
        
        res = iron_metadata_read_row(&assembly->metadata, token, &member_ref);
        if (!IRON_RESULT_OK(res)) {
            return res;
        }
        
        method_name = iron_metadata_get_string(&assembly->metadata, member_ref.name);

        /* Decode the class (MemberRefParent coded index) */
        /* MemberRefParent: TypeDef(0), TypeRef(1), ModuleRef(2), MethodDef(3), TypeSpec(4) */
        class_token = iron_metadata_decode_coded(&assembly->metadata, 
                                                  IRON_CODED_MEMBER_REF_PARENT,
                                                  member_ref.class_);
        class_table = (class_token >> 24) & 0xFF;
        
        if (class_table == IRON_TABLE_TYPE_REF) {
            /* Reference to type in another assembly (usually corlib) */
            iron_type_ref_row_t type_ref;
            res = iron_metadata_read_row(&assembly->metadata, class_token, &type_ref);
            if (IRON_RESULT_OK(res)) {
                type_name = iron_metadata_get_string(&assembly->metadata, type_ref.name);
                type_namespace = iron_metadata_get_string(&assembly->metadata, type_ref.namespace_);
            }
        }
        else if (class_table == IRON_TABLE_TYPE_DEF) {
            /* Reference to type in same assembly */
            iron_type_def_row_t type_def;
            res = iron_metadata_read_row(&assembly->metadata, class_token, &type_def);
            if (IRON_RESULT_OK(res)) {
                type_name = iron_metadata_get_string(&assembly->metadata, type_def.name);
                type_namespace = iron_metadata_get_string(&assembly->metadata, type_def.namespace_);
            }
        }
        else if (class_table == IRON_TABLE_TYPE_SPEC) {
            iron_runtime_method_t *definition_method;
            iron_runtime_type_t *constructed_type;

            IRON_DEBUG_EXEC("TypeSpec: class_token=0x%08X method=%s", class_token, method_name);
            constructed_type = resolve_type_spec(thread, assembly, class_token);
            /* A parent the loader refuses (an expanding generic instance, II.9.2) makes the member unresolvable; .NET
             * raises TypeLoadException for the type (throw_unresolved_token). Its generic definition is no substitute. */
            if (!constructed_type) {
                return IRON_ERROR(IRON_ERR_TYPE_NOT_FOUND, "The parent TypeSpec of the MemberRef does not load");
            }
            if (constructed_type->kind == IRON_KIND_ARRAY && method_name) {
                const iron_u8 *signature_data;
                iron_u32 signature_size;
                iron_u32 parameter_count;

                signature_data = NULL;
                signature_size = 0;
                if (!IRON_RESULT_OK(iron_metadata_get_blob(&assembly->metadata, member_ref.signature, &signature_data, &signature_size))) {
                    return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Cannot read an array method signature");
                }

                parameter_count = get_method_param_count_from_sig(signature_data, signature_size);
                *out_method = cache_array_method(ctx, assembly, token, method_name, constructed_type, parameter_count);
                if (*out_method) {
                    return IRON_SUCCESS;
                }
                return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Unsupported array method signature");
            }

            definition_method = iron_resolve_method_token(assembly, token);
            *out_method = find_bound_method(constructed_type, definition_method);
            if (!*out_method) {
                *out_method = definition_method;
            }
            if (*out_method) {
                IRON_DEBUG_EXEC("TypeSpec resolved: method=%s", (*out_method)->name);
                update_method_assembly(*out_method, out_assembly);
                return IRON_SUCCESS;
            }
            IRON_DEBUG_EXEC("TypeSpec: iron_resolve_method_token returned NULL");
        }

        resolved_definition = iron_resolve_method_token(assembly, token);
        *out_method = resolved_definition;
        if (*out_method && !(*out_method)->is_internal_call) {
            update_method_assembly(*out_method, out_assembly);
            return IRON_SUCCESS;
        }
        *out_method = NULL;
        
        /* Build full type name for internal call lookup */
        if (type_name && method_name) {
            iron_internal_call_fn icall = NULL;
            const char *key_ptr;
            char key[IRON_INTERNAL_CALL_KEY_SIZE];
            iron_u32 param_count = 0;
            const iron_u8 *sig_data = NULL;
            iron_u32 sig_size = 0;
            
            /* Get signature from blob and build signature string using metadata */
            if (member_ref.signature > 0) {
                res = iron_metadata_get_blob(&assembly->metadata, member_ref.signature,
                                              &sig_data, &sig_size);
                if (IRON_RESULT_OK(res)) {
                    char sig_str[IRON_INTERNAL_CALL_SIGNATURE_SIZE];
                    param_count = get_method_param_count_from_sig(sig_data, sig_size);
                    
                    /* Try with parsed signature first */
                    if (build_signature_string_with_metadata(&assembly->metadata, sig_data, sig_size, sig_str, sizeof(sig_str)) &&
                        format_internal_call_key(key, sizeof(key), type_namespace, type_name, method_name, sig_str)) {
                        IRON_DEBUG_EXEC("Looking up internal call: %s", key);
                        key_ptr = iron_intern_cstr(&ctx->domain->interner, key);
                        iron_hashmap_get(&ctx->internal_calls, &key_ptr, &icall);
                    }
                }
            } else if (format_internal_call_key(key, sizeof(key), type_namespace, type_name, method_name, "")) {
                /* No signature - try empty */
                key_ptr = iron_intern_cstr(&ctx->domain->interner, key);
                iron_hashmap_get(&ctx->internal_calls, &key_ptr, &icall);
            }
            
            if (icall) {
                iron_bool is_static;

                if (resolved_definition) {
                    resolved_definition->internal_call = icall;
                    *out_method = resolved_definition;
                    update_method_assembly(*out_method, out_assembly);
                    return IRON_SUCCESS;
                }

                is_static = sig_data && sig_size > 0 && (sig_data[0] & 0x20) == 0;
                *out_method = cache_internal_method(ctx, assembly, token, method_name, icall, param_count, is_static, NULL);
                if (!*out_method) {
                    return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to cache internal method");
                }

                return IRON_SUCCESS;
            } else {
                /* Log unresolved method with full details */
                IRON_WARN_EXEC("Unresolved method: %s%s%s::%s (token 0x%08X, params=%u)",
                              type_namespace ? type_namespace : "", type_namespace && type_namespace[0] ? "." : "", type_name, method_name, token, param_count);
            }
        }
        
        return IRON_ERROR(IRON_ERR_NOT_FOUND, "MemberRef method not resolved");
    }
    
    return IRON_ERROR(IRON_ERR_INVALID_TOKEN, "Unsupported method token type");
}

/* resolve_method_token_uncached, cached per calling method (token_cache.h). */
static iron_result_t resolve_method_token(iron_thread_context_t *thread,
                                          iron_u32 token,
                                          iron_runtime_method_t **out_method,
                                          iron_assembly_t **out_assembly)
{
    iron_runtime_method_t *caller = thread && thread->current_frame ? thread->current_frame->method : NULL;
    const iron_token_cache_entry_t *entry = caller ? iron_token_cache_find(caller->token_cache, token, IRON_TOKEN_CACHE_METHOD) : NULL;
    iron_assembly_t *assembly = NULL;
    iron_result_t result;

    if (entry && out_method) {
        *out_method = (iron_runtime_method_t *)entry->value;
        if (out_assembly) {
            *out_assembly = entry->assembly;
        }
        return IRON_SUCCESS;
    }
    result = resolve_method_token_uncached(thread, token, out_method, &assembly);
    if (out_assembly) {
        *out_assembly = assembly;
    }
    if (IRON_RESULT_OK(result) && out_method && *out_method) {
        if (caller) {
            iron_token_cache_store(&caller->token_cache, token, IRON_TOKEN_CACHE_METHOD, *out_method, assembly);
        }
    }
    return result;
}

static iron_result_t allocate_array_for_constructor(iron_exec_context_t *ctx,
                                                    iron_eval_stack_t *stack,
                                                    iron_runtime_method_t *method,
                                                    void **array)
{
    iron_u32 lengths[IRON_ARRAY_MAX_RANK];
    iron_i32 lower_bounds[IRON_ARRAY_MAX_RANK];
    iron_u32 first_argument;
    iron_u32 rank;
    iron_u32 dimension;
    iron_bool has_explicit_lower_bounds;

    if (!ctx || !stack || !method || !array || !method->declaring_type || method->declaring_type->kind != IRON_KIND_ARRAY) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid multidimensional array constructor state");
    }

    *array = NULL;

    rank = method->declaring_type->array_rank;
    has_explicit_lower_bounds = method->param_count == rank * 2U;
    if (rank == 0 || rank > IRON_ARRAY_MAX_RANK || (!has_explicit_lower_bounds && method->param_count != rank) || stack->size < method->param_count) {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Multidimensional array constructor signature does not match its rank");
    }

    first_argument = stack->size - method->param_count;
    for (dimension = 0; dimension < rank; dimension++) {
        iron_stack_value_t lower_bound_value;
        iron_stack_value_t length_value;

        memset(&lower_bound_value, 0, sizeof(lower_bound_value));
        lower_bound_value.type = IRON_VAL_I32;
        if (has_explicit_lower_bounds) {
            lower_bound_value = stack->data[first_argument + dimension * 2U];
            length_value = stack->data[first_argument + dimension * 2U + 1U];
        } else {
            length_value = stack->data[first_argument + dimension];
        }

        if (lower_bound_value.type != IRON_VAL_I32 || length_value.type != IRON_VAL_I32) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Multidimensional array bounds must be Int32 values");
        }
        if (length_value.value.i32 < 0) {
            return IRON_ERROR(IRON_ERR_ARITHMETIC_OVERFLOW, "Array dimensions must be non-negative");
        }

        lower_bounds[dimension] = lower_bound_value.value.i32;
        lengths[dimension] = (iron_u32)length_value.value.i32;
        if ((lengths[dimension] == 0 && lower_bounds[dimension] == INT_MIN) ||
            (lengths[dimension] > 0 && (iron_i64)lower_bounds[dimension] + (iron_i64)lengths[dimension] - 1 > INT_MAX)) {
            return IRON_ERROR(IRON_ERR_ARITHMETIC_OVERFLOW, "Array bounds exceed the Int32 index range");
        }
    }

    *array = iron_gc_alloc_mdarray(ctx, method->declaring_type, lengths, lower_bounds, rank);
    if (!*array) {
        return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a multidimensional array");
    }

    return IRON_SUCCESS;
}

/* Call a method - handles internal calls and IL methods */
static iron_result_t call_method(iron_thread_context_t *thread,
                                 iron_runtime_method_t *method,
                                 iron_assembly_t *assembly,
                                 iron_bool is_newobj)
{
    iron_exec_context_t *ctx;
    iron_eval_stack_t *stack;
    iron_u32 param_count;
    iron_u32 argument_base;
    iron_stack_value_t *args = NULL;
    iron_stack_value_t result;
    iron_result_t res;
    void *new_obj = NULL;
    iron_bool string_constructor;
    iron_u8 call_flags;
    iron_u32 required_stack_values;
    
    if (!thread || !method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    ctx = thread->exec_ctx;
    stack = &thread->eval_stack;
    param_count = method->param_count;
    call_flags = method_call_flags(method);
    string_constructor = is_newobj && (call_flags & IRON_CALL_FLAG_STRING_CTOR) != 0;
    required_stack_values = method->param_count;
    if (!is_newobj && (method->attrs & IRON_METHOD_STATIC) == 0) {
        if (required_stack_values == UINT32_MAX) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Method argument count exceeds the evaluation-stack limit");
        }
        required_stack_values++;
    }
    if (stack->size < required_stack_values) {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Evaluation stack does not contain all method arguments");
    }
    
    (void)assembly; /* May be used later for method body loading */
    
    memset(&result, 0, sizeof(result));
    result.type = IRON_VAL_VOID;

    /* I.8.9.5: without beforefieldinit, a constructor call, a static method call and an instance method call of a
     * value type run the type initializer first (the initializer itself and the initializing thread pass). */
    if (method->kind != IRON_METHOD_STATIC_CONSTRUCTOR) {
        iron_type_init_trigger_t trigger = is_newobj || method->kind == IRON_METHOD_CONSTRUCTOR ? IRON_TYPE_INIT_CONSTRUCTOR
                                         : (method->attrs & IRON_METHOD_STATIC) != 0 ? IRON_TYPE_INIT_STATIC_METHOD
                                                                                     : IRON_TYPE_INIT_INSTANCE_METHOD;

        if (iron_type_init_required(method->declaring_type, trigger) && !IRON_RESULT_OK(iron_type_init_static(method->declaring_type, ctx))) {
            return thread->exception_state.current_exception ? IRON_ERROR(IRON_ERR_EXCEPTION, "The type initializer threw")
                                                             : IRON_ERROR(IRON_ERR_EXECUTION, "The type initializer failed");
        }
    }
    
    /* For newobj, we need to allocate the object first */
    if (is_newobj && method->declaring_type && method->declaring_type->kind == IRON_KIND_ARRAY) {
        res = allocate_array_for_constructor(ctx, stack, method, &new_obj);
        if (!IRON_RESULT_OK(res)) {
            return convert_managed_call_error(thread, res);
        }
    } else if (is_newobj && method->declaring_type && !string_constructor) {
        iron_gc_t *gc = (iron_gc_t *)&ctx->gc;
        iron_u32 alloc_size = method->declaring_type->instance_size;

        if (alloc_size == 0) {
            return IRON_ERROR(IRON_ERR_INVALID_TYPE, "Cannot allocate a type without a computed instance layout");
        }
        
        new_obj = iron_gc_alloc_object(gc, method->declaring_type, alloc_size);
        if (!new_obj) {
            return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate object");
        }
        /* Zero-initialize the object */
        memset(new_obj, 0, alloc_size);
    }
    
    /* The arguments stay on the evaluation stack during the call, where the GC sees them; the callee's frame starts
     * above them, and they are dropped when the call returns. A constructor's new object goes in below them. */
    {
        iron_bool is_instance = !is_newobj && (method->attrs & IRON_METHOD_STATIC) == 0;
        iron_u32 total_args = param_count + (is_instance ? 1 : 0);

        argument_base = stack->size - total_args;
        if (is_newobj) {
            if (stack->size >= stack->capacity) {
                iron_fail_fast("Stack overflow.");
            }
            memmove(&stack->data[argument_base + 1], &stack->data[argument_base], (iron_size)total_args * sizeof(iron_stack_value_t));
            memset(&stack->data[argument_base], 0, sizeof(iron_stack_value_t));
            stack->data[argument_base].type = IRON_VAL_OBJ;
            stack->data[argument_base].value.obj = new_obj;
            stack->size++;
            total_args++;
        }
        args = total_args != 0 ? &stack->data[argument_base] : NULL;
        param_count = total_args;
    }

    if (!is_newobj && method->is_internal_call && param_count != 0 && args[0].type == IRON_VAL_BYREF && method->declaring_type &&
        (method->declaring_type->kind == IRON_KIND_VALUETYPE || method->declaring_type->kind == IRON_KIND_ENUM)) {
        if (!push_storage_value(ctx, stack, stack_value_address(&args[0]), method->declaring_type)) {
            stack->size = argument_base;
            return convert_managed_call_error(thread, IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to materialize a value-type receiver"));
        }
        args[0] = iron_stack_pop(stack);
    }
    
    /* Check if this is an internal call */
    if (call_flags & IRON_CALL_FLAG_DELEGATE_CTOR) {
        res = initialize_delegate(method->declaring_type, args, param_count);
    } else if (call_flags & IRON_CALL_FLAG_DELEGATE_INVOKE) {
        res = invoke_delegate(ctx, method->declaring_type, args, param_count, &result);
    } else if (method->is_internal_call && method->internal_call) {
        iron_internal_call_fn icall = method->internal_call;
        res = icall(ctx, args, param_count, &result);
    } else if (method->is_internal_call) {
        /* Try to find internal call by name */
        iron_internal_call_fn icall = iron_lookup_internal_call(ctx, method);
        if (icall) {
            res = icall(ctx, args, param_count, &result);
        } else {
            res = IRON_ERROR(IRON_ERR_NOT_FOUND, "Internal call not registered");
        }
    } else {
        /* Execute IL method */
        res = iron_exec_method(ctx, method, args, param_count, &result);
    }
    
    if (!IRON_RESULT_OK(res)) {
        log_call_failure("Call failed", method, res);
        res = convert_managed_call_error(thread, res);
    }

    stack->size = argument_base;
    if (!IRON_RESULT_OK(res)) {
        return res;
    }
    
    /* Push result onto stack */
    if (is_newobj) {
        void *constructed_value;

        constructed_value = string_constructor && result.type == IRON_VAL_OBJ ? result.value.obj : new_obj;
        if (method->declaring_type &&
            (method->declaring_type->kind == IRON_KIND_VALUETYPE || method->declaring_type->kind == IRON_KIND_ENUM)) {
            iron_stack_value_t value;

            memset(&value, 0, sizeof(value));
            value.type = IRON_VAL_VALUETYPE;
            value.value.obj = constructed_value;
            iron_stack_push(stack, value);
        } else {
            iron_stack_push_obj(stack, constructed_value);
        }
    } else {
        if (result.type != IRON_VAL_VOID) {
            IRON_TRACE_EXEC("call_method: pushing result type=%d value=%d", result.type, result.value.i32);
            iron_stack_push(stack, result);
        }
    }
    
    return IRON_SUCCESS;
}

iron_result_t iron_exec_call(iron_thread_context_t *thread, iron_runtime_method_t *method, iron_u32 arg_count)
{
    if (!thread || !method) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    if (!IRON_RESULT_OK(iron_method_load_signature(method)) ||
        arg_count != method->param_count + ((method->attrs & IRON_METHOD_STATIC) == 0 ? 1u : 0u)) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Argument count differs from the method's signature");
    }
    return call_method(thread, method, NULL, IRON_FALSE);
}

/* ============================================================================
 * GC Allocation Wrappers (exec.h API)
 * ============================================================================ */

void *iron_gc_alloc(iron_exec_context_t *ctx, iron_runtime_type_t *type)
{
    if (!ctx || !type) {
        return NULL;
    }

    return iron_gc_alloc_object(&ctx->gc, type, type->instance_size);
}

void *iron_gc_alloc_array(iron_exec_context_t *ctx,
                          iron_runtime_type_t *element_type,
                          iron_u32 length)
{
    iron_size element_size;
    
    if (!ctx) {
        return NULL;
    }
    
    element_size = iron_type_storage_size(element_type);
    if (element_size == 0) {
        return NULL;
    }
    
    return iron_gc_alloc_array_raw(&ctx->gc, element_type, element_size, length);
}

void *iron_gc_alloc_mdarray(iron_exec_context_t *ctx,
                            iron_runtime_type_t *array_type,
                            const iron_u32 *lengths,
                            const iron_i32 *lower_bounds,
                            iron_u32 rank)
{
    iron_size element_size;

    if (!ctx || !array_type || !array_type->element) {
        return NULL;
    }

    element_size = iron_type_storage_size(array_type->element);
    if (element_size == 0) {
        return NULL;
    }

    return iron_gc_alloc_mdarray_raw(&ctx->gc, array_type, array_type->element, element_size, lengths, lower_bounds, rank);
}

void *iron_gc_alloc_string(iron_exec_context_t *ctx,
                           const iron_u16 *chars,
                           iron_u32 length)
{
    iron_runtime_type_t *string_type;
    void *str;
    iron_u32 *len_ptr;
    iron_u16 *data_ptr;
    iron_size size;
    
    if (!ctx) return NULL;

    /* String layout: 4-byte length + UTF-16 chars */
    if (!iron_size_mul_add(length, sizeof(iron_u16), sizeof(iron_u32), &size)) {
        return NULL;
    }
    string_type = ctx->domain ? iron_domain_well_known_type(ctx->domain, IRON_WELL_KNOWN_STRING) : NULL;
    if (!string_type) {
        return NULL;
    }

    str = iron_gc_alloc_object(&ctx->gc, string_type, size);
    
    if (str) {
        len_ptr = (iron_u32 *)str;
        *len_ptr = length;
        data_ptr = (iron_u16 *)((iron_u8 *)str + sizeof(iron_u32));
        if (chars) {
            memcpy(data_ptr, chars, length * sizeof(iron_u16));
        }
    }
    
    return str;
}

void *iron_gc_box(iron_exec_context_t *ctx,
                  iron_runtime_type_t *type,
                  const void *value)
{
    void *boxed;
    
    if (!ctx || !type || !value) return NULL;
    
    boxed = iron_gc_alloc_object(&ctx->gc, type, type->instance_size);
    if (boxed) {
        memcpy(boxed, value, type->instance_size);
    }
    
    return boxed;
}

void *iron_gc_unbox(void *obj, iron_runtime_type_t *type)
{
    (void)type;
    /* For boxed value types, the object data IS the value */
    return obj;
}

iron_runtime_type_t *iron_exec_resolve_type_token(iron_thread_context_t *thread, iron_token_t token)
{
    return resolve_runtime_type_token(thread, token);
}

iron_runtime_field_t *iron_exec_resolve_field_token(iron_thread_context_t *thread, iron_token_t token)
{
    iron_assembly_t *assembly = thread ? get_frame_assembly(thread->current_frame) : NULL;

    return assembly ? resolve_runtime_field(thread, assembly, token) : NULL;
}

iron_runtime_method_t *iron_exec_resolve_method_token(iron_thread_context_t *thread, iron_token_t token)
{
    iron_runtime_method_t *method = NULL;
    iron_assembly_t *assembly = NULL;

    return IRON_RESULT_OK(resolve_method_token(thread, token, &method, &assembly)) ? method : NULL;
}

iron_runtime_type_t *iron_exec_resolve_signature_type(iron_thread_context_t *thread, iron_sig_reader_t *reader)
{
    iron_assembly_t *assembly = thread ? get_frame_assembly(thread->current_frame) : NULL;

    return assembly ? resolve_type_signature(thread, assembly, reader) : NULL;
}

iron_result_t iron_exec_invoke_runtime_method(iron_exec_context_t *ctx, iron_runtime_method_t *method, iron_stack_value_t *args,
                                              iron_u32 arg_count, iron_stack_value_t *result)
{
    iron_u8 flags = method_call_flags(method);

    if ((flags & IRON_CALL_FLAG_DELEGATE_INVOKE) != 0) {
        return invoke_delegate(ctx, method->declaring_type, args, arg_count, result);
    }
    if ((flags & IRON_CALL_FLAG_DELEGATE_CTOR) != 0) {
        return initialize_delegate(method->declaring_type, args, arg_count);
    }
    return IRON_ERROR(IRON_ERR_NOT_IMPLEMENTED, "Runtime-implemented method without an implementation");
}

/* Whether a value of the delegate's type from may be passed where the target expects to (a parameter, from the
 * delegate's Invoke into the target method) or returned (from the target into Invoke): the same type, or reference
 * types related by assignability (parameter contravariance and return covariance, as .NET's delegate binding allows;
 * II.14.6.1 states the relation for verifiable binding). */
static iron_bool delegate_type_compatible(iron_runtime_type_t *from, iron_runtime_type_t *to)
{
    if (from == to) {
        return IRON_TRUE;
    }
    if (!from || !to || !iron_type_is_managed_reference(from) || !iron_type_is_managed_reference(to)) {
        return IRON_FALSE;
    }
    return iron_type_is_assignable_to(from, to);
}

static iron_bool type_is_void(const iron_runtime_type_t *type)
{
    return !type || type->element_type == IRON_TYPE_VOID || iron_type_is_well_known(type, IRON_WELL_KNOWN_VOID);
}

iron_result_t iron_delegate_bind(iron_exec_context_t *ctx, iron_runtime_type_t *delegate_type, void *target, iron_runtime_method_t *method,
                                 iron_bool allow_closed_static, void **result)
{
    iron_runtime_method_t *invoke;
    iron_thread_context_t *thread;
    iron_bool is_static;
    iron_u32 invoke_count;
    iron_u32 method_count;
    iron_u32 shift;
    iron_u32 index;
    iron_bool acquired;
    iron_result_t status;
    void *delegate_object;
    iron_stack_value_t args[3];
    iron_u32 stack_base;

    if (!ctx || !delegate_type || !method || !result) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid delegate binding parameters");
    }
    *result = NULL;
    thread = iron_exec_get_current_thread(ctx);
    acquired = iron_exec_enter_execution(ctx);
    invoke = type_is_delegate(delegate_type) ? iron_type_find_method(delegate_type, "Invoke") : NULL;
    if (!invoke || !IRON_RESULT_OK(iron_method_load_signature(invoke)) || !IRON_RESULT_OK(iron_method_load_signature(method))) {
        iron_exec_leave_execution(ctx, acquired);
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Not a delegate type with an Invoke method");
    }
    is_static = (method->attrs & IRON_METHOD_STATIC) != 0;
    invoke_count = invoke->param_count;
    method_count = method->param_count + (is_static ? 0u : 1u);

    /* II.14.6: closed when the target has one parameter more than Invoke (this, or a static method's first parameter,
     * bound to target), open otherwise (open static, or open instance with Invoke's first argument as this). */
    if (method_count == invoke_count + 1u) {
        iron_runtime_type_t *first = is_static ? (method->params && method->params[0] ? method->params[0]->param_type : NULL)
                                               : method->declaring_type;

        if (is_static && !allow_closed_static) {
            status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "A static method closed over its first argument is not allowed here");
            goto done;
        }
        if (target) {
            iron_runtime_type_t *target_type = iron_managed_reference_get_type(ctx->domain, target);

            if (!first || !target_type || (!iron_type_is_assignable_to(target_type, first) &&
                                            !(!is_static && target_type == first))) {
                status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "The target is not assignable to the method's first parameter");
                goto done;
            }
            if (!is_static && (method->attrs & IRON_METHOD_VIRTUAL) != 0) {
                method = iron_exec_resolve_virtual(target_type, method);
            }
        } else if (!first || !iron_type_is_managed_reference(first)) {
            status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "A null target cannot be bound to a value-type parameter");
            goto done;
        }
        shift = 1u;
    } else if (method_count == invoke_count && !target) {
        if (!is_static) {
            iron_runtime_type_t *first = invoke->params && invoke->params[0] ? invoke->params[0]->param_type : NULL;
            iron_runtime_type_t *owner = method->declaring_type;
            iron_bool by_value_owner = owner && (owner->kind == IRON_KIND_VALUETYPE || owner->kind == IRON_KIND_ENUM);

            if (!first || (by_value_owner ? !(first->kind == IRON_KIND_BYREF && first->element == owner)
                                          : !delegate_type_compatible(first, owner))) {
                status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invoke's first parameter is not the method's this");
                goto done;
            }
        }
        shift = 0u;
    } else {
        status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "The method's parameter count does not match the delegate");
        goto done;
    }

    for (index = 0; index < method->param_count; index++) {
        iron_u32 method_index = index;
        iron_u32 invoke_index;
        iron_runtime_type_t *method_type = method->params && method->params[method_index] ? method->params[method_index]->param_type : NULL;

        /* Parameter index of Invoke that feeds this parameter: the target's first one is bound (closed static), an
         * instance method's are shifted by the this that Invoke's first argument or the target supplies. */
        if (is_static) {
            if (shift == 1u && index == 0) {
                continue;
            }
            invoke_index = index - shift;
        } else {
            invoke_index = index + (shift == 1u ? 0u : 1u);
        }
        if (invoke_index >= invoke_count || !invoke->params || !invoke->params[invoke_index] ||
            !delegate_type_compatible(invoke->params[invoke_index]->param_type, method_type)) {
            status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "A parameter type of the method does not accept the delegate's");
            goto done;
        }
    }
    if (type_is_void(invoke->return_type) != type_is_void(method->return_type) ||
        (!type_is_void(invoke->return_type) && !delegate_type_compatible(method->return_type, invoke->return_type))) {
        status = IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "The method's return type is not assignable to the delegate's");
        goto done;
    }

    /* The target stays on the evaluation stack, rooted, while the delegate is allocated. */
    stack_base = thread->eval_stack.size;
    iron_stack_push_obj(&thread->eval_stack, target);
    delegate_object = iron_gc_alloc_object(&ctx->gc, delegate_type, delegate_type->instance_size);
    if (!delegate_object) {
        thread->eval_stack.size = stack_base;
        status = IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate a delegate");
        goto done;
    }
    memset(delegate_object, 0, delegate_type->instance_size);
    memset(args, 0, sizeof(args));
    args[0].type = IRON_VAL_OBJ;
    args[0].value.obj = delegate_object;
    args[1].type = IRON_VAL_OBJ;
    args[1].value.obj = target;
    args[2].type = IRON_VAL_METHOD_PTR;
    args[2].value.ptr = method;
    status = initialize_delegate(delegate_type, args, 3);
    thread->eval_stack.size = stack_base;
    if (IRON_RESULT_OK(status)) {
        *result = delegate_object;
    }

done:
    iron_exec_leave_execution(ctx, acquired);
    return status;
}
