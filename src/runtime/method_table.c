/*
 * IronNet CLR Interpreter
 * method_table.c - Method tables (ECMA-335 II.10.3) and interface maps (II.12.2), and the implementation lookup built
 * on them
 */

#include "loader.h"
#include <string.h>

/* A MethodImpl row of a type (II.22.27): the virtual method it implements, as a member of its owner in the type's
 * generic context, and the body that implements it, a method of the type. */
typedef struct iron_method_impl {
    iron_runtime_method_t *declaration;
    iron_runtime_method_t *body;
} iron_method_impl_t;

/* Default implementations of one interface method considered when choosing the most specific one. */
#define IRON_DEFAULT_METHOD_CANDIDATES 32u

enum {
    METHOD_TABLE_NONE = 0,
    METHOD_TABLE_BUILDING,
    METHOD_TABLE_BUILT,
    METHOD_TABLE_FAILED
};

static iron_runtime_method_t *method_by_token(const iron_runtime_type_t *type, const iron_runtime_method_t *definition)
{
    iron_u32 index;

    if (!type || !definition) {
        return NULL;
    }
    for (index = 0; index < type->method_count; index++) {
        iron_runtime_method_t *method = type->methods[index];

        if (method && method->token == definition->token && method->declaring_type && definition->declaring_type &&
            method->declaring_type->module == definition->declaring_type->module) {
            return method;
        }
    }
    return NULL;
}

static iron_bool read_method_impl(iron_runtime_type_t *type, iron_u32 row_index, iron_method_impl_t *out)
{
    iron_assembly_t *assembly = type->module->assembly;
    iron_method_impl_row_t row;
    iron_token_t declaration_token;
    iron_runtime_method_t *declaration;
    iron_runtime_type_t *owner;

    if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_IMPL, row_index), &row)) ||
        row.class_ != IRON_TOKEN_INDEX(type->token)) {
        return IRON_FALSE;
    }

    declaration_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_METHOD_DEF_OR_REF, row.method_declaration);
    declaration = iron_resolve_method_token(assembly, declaration_token);
    if (!declaration || !declaration->declaring_type) {
        return IRON_FALSE;
    }

    /* A declaration on a generic type names it through a TypeSpec (IComparer<!0>::Compare); its owner is that type
     * instantiated over the arguments of type, and the declaration the owner's method of the same row. */
    owner = declaration->declaring_type;
    if (IRON_TOKEN_TABLE(declaration_token) == IRON_TABLE_MEMBER_REF) {
        iron_member_ref_row_t member_ref;
        iron_token_t parent_token;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, declaration_token, &member_ref))) {
            return IRON_FALSE;
        }
        parent_token = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_MEMBER_REF_PARENT, member_ref.class_);
        if (IRON_TOKEN_TABLE(parent_token) == IRON_TABLE_TYPE_SPEC) {
            owner = iron_type_spec_resolve(assembly, parent_token, type->is_generic_instance ? type->generic_args : type->generic_params,
                                           type->is_generic_instance ? type->generic_arg_count : type->generic_param_count);
        }
    }
    out->declaration = owner == declaration->declaring_type ? declaration : method_by_token(owner, declaration);
    out->body = method_by_token(type, iron_resolve_method_token(assembly, iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_METHOD_DEF_OR_REF, row.method_body)));
    return out->declaration && out->body;
}

/* Each MethodImpl row of type, in row order; returns IRON_FALSE as soon as visit does. */
static iron_bool for_each_method_impl(iron_runtime_type_t *type, iron_bool (*visit)(iron_runtime_type_t *, const iron_method_impl_t *, void *), void *context)
{
    iron_u32 row_index;
    iron_u32 row_end;

    if (!type->module || !type->module->assembly || IRON_TOKEN_TABLE(type->token) != IRON_TABLE_TYPE_DEF) {
        return IRON_TRUE;
    }
    iron_metadata_key_rows(&type->module->assembly->metadata, IRON_TABLE_METHOD_IMPL, IRON_TOKEN_INDEX(type->token), &row_index, &row_end);
    for (; row_index < row_end; row_index++) {
        iron_method_impl_t impl;

        if (read_method_impl(type, row_index, &impl) && !visit(type, &impl, context)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* Signature identity for overriding (II.10.3, I.8.6.1.5): the same types, except that the method's own generic
 * parameters are compared by position, since each method has its own. Custom modifiers are not compared. */
static iron_bool signature_types_match(const iron_runtime_type_t *left, const iron_runtime_type_t *right, iron_u32 depth)
{
    iron_u32 index;

    if (left == right) {
        return IRON_TRUE;
    }
    if (!left || !right || depth >= IRON_SIGNATURE_MAX_DEPTH || left->kind != right->kind || left->element_type != right->element_type) {
        return IRON_FALSE;
    }
    if (left->kind == IRON_KIND_GENERIC_PARAM) {
        return left->element_type == IRON_TYPE_MVAR && left->generic_parameter_position == right->generic_parameter_position;
    }
    if (left->element || right->element) {
        return left->array_rank == right->array_rank && signature_types_match(left->element, right->element, depth + 1);
    }
    if (!left->is_generic_instance || !right->is_generic_instance || left->generic_definition != right->generic_definition ||
        left->generic_arg_count != right->generic_arg_count) {
        return IRON_FALSE;
    }
    for (index = 0; index < left->generic_arg_count; index++) {
        if (!signature_types_match(left->generic_args[index], right->generic_args[index], depth + 1)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

static iron_bool signatures_match(iron_runtime_method_t *left, iron_runtime_method_t *right)
{
    iron_u32 index;

    if (left == right) {
        return IRON_TRUE;
    }
    if (!left->name || !right->name || strcmp(left->name, right->name) != 0 || left->generic_param_count != right->generic_param_count ||
        !IRON_RESULT_OK(iron_method_load_signature(left)) || !IRON_RESULT_OK(iron_method_load_signature(right)) ||
        left->param_count != right->param_count || !signature_types_match(left->return_type, right->return_type, 0)) {
        return IRON_FALSE;
    }
    for (index = 0; index < left->param_count; index++) {
        if (!signature_types_match(left->params[index]->param_type, right->params[index]->param_type, 0)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* II.10.3.3: with the strict flag (CheckAccessOnOverride), only a method the overriding type can access is
 * overridden; private methods never are, assembly and family-and-assembly ones only from the same assembly. */
static iron_bool overridable_from(const iron_runtime_method_t *candidate, const iron_runtime_method_t *method)
{
    iron_u16 access = candidate->attrs & IRON_METHOD_ACCESS_MASK;

    if ((method->attrs & IRON_METHOD_CHECK_ACCESS) == 0) {
        return IRON_TRUE;
    }
    if (access == IRON_METHOD_PRIVATE || access == IRON_METHOD_COMPILER_CONTROLLED) {
        return IRON_FALSE;
    }
    if (access == IRON_METHOD_ASSEM || access == IRON_METHOD_FAM_AND_ASSEM) {
        return candidate->declaring_type->module->assembly == method->declaring_type->module->assembly;
    }
    return IRON_TRUE;
}

/* II.10.3.1 and II.10.3.4: a virtual method without newslot overrides the most derived inherited virtual method of its
 * name and signature (seen as the method that introduced a slot or as the one that fills it), and with it every slot
 * that method fills; otherwise it introduces a slot. A final method cannot be overridden (II.15.4.2.2). */
static iron_bool place_virtual_method(iron_runtime_type_t *type, iron_u32 inherited_count, iron_runtime_method_t *method)
{
    iron_u32 slot;

    if ((method->attrs & IRON_METHOD_VTABLE_MASK) != IRON_METHOD_NEW_SLOT) {
        for (slot = inherited_count; slot-- > 0;) {
            iron_vtable_slot_t *entry = &type->vtable[slot];
            iron_runtime_method_t *overridden;
            iron_u32 other;

            if (!((overridable_from(entry->declaration, method) && signatures_match(entry->declaration, method)) ||
                  (overridable_from(entry->implementation, method) && signatures_match(entry->implementation, method)))) {
                continue;
            }
            overridden = entry->implementation;
            if ((overridden->attrs & IRON_METHOD_FINAL) != 0) {
                return IRON_FALSE;
            }
            for (other = 0; other < type->vtable_count; other++) {
                if (type->vtable[other].implementation == overridden) {
                    type->vtable[other].implementation = method;
                }
            }
            entry->implementation = method;
            method->slot = slot;
            method->has_slot = IRON_TRUE;
            return IRON_TRUE;
        }
    }

    slot = type->vtable_count++;
    type->vtable[slot].declaration = method;
    type->vtable[slot].implementation = method;
    method->slot = slot;
    method->has_slot = IRON_TRUE;
    return IRON_TRUE;
}

/* A MethodImpl whose declaration is a virtual method of a base class puts its body in that method's slot (II.10.3.2);
 * those for interface methods are applied by the interface map. */
static iron_bool apply_class_method_impl(iron_runtime_type_t *type, const iron_method_impl_t *impl, void *context)
{
    (void)context;
    if (impl->declaration->declaring_type->kind == IRON_KIND_INTERFACE) {
        return IRON_TRUE;
    }
    if (!impl->declaration->has_slot || impl->declaration->slot >= type->vtable_count || !impl->body->has_slot ||
        (impl->body->attrs & IRON_METHOD_VIRTUAL) == 0) {
        return IRON_FALSE;
    }
    type->vtable[impl->declaration->slot].implementation = impl->body;
    return IRON_TRUE;
}

static iron_bool build_vtable(iron_runtime_type_t *type)
{
    iron_runtime_type_t *parent = type->kind == IRON_KIND_INTERFACE ? NULL : type->base_type;
    iron_allocator_t *allocator = type->module && type->module->assembly ? type->module->assembly->allocator : NULL;
    iron_u32 inherited_count = 0;
    iron_u32 capacity;
    iron_u32 index;

    if (parent) {
        if (!IRON_RESULT_OK(iron_type_load_method_table(parent))) {
            return IRON_FALSE;
        }
        inherited_count = parent->vtable_count;
    }
    if (type->kind == IRON_KIND_INTERFACE) {
        /* An interface method's slot is its position in the interface, which indexes interface map entries. */
        for (index = 0; index < type->method_count; index++) {
            if (type->methods[index]) {
                type->methods[index]->slot = index;
                type->methods[index]->has_slot = IRON_TRUE;
            }
        }
        return IRON_TRUE;
    }

    capacity = inherited_count;
    for (index = 0; index < type->method_count; index++) {
        if (type->methods[index] && (type->methods[index]->attrs & IRON_METHOD_VIRTUAL) != 0) {
            capacity++;
        }
    }
    if (capacity == 0) {
        return IRON_TRUE;
    }
    if (!allocator && parent && parent->module && parent->module->assembly) {
        allocator = parent->module->assembly->allocator;
    }
    if (!allocator || capacity < inherited_count) {
        return IRON_FALSE;
    }
    type->vtable = (iron_vtable_slot_t *)iron_alloc(allocator, (iron_size)capacity * sizeof(iron_vtable_slot_t));
    if (!type->vtable) {
        return IRON_FALSE;
    }
    type->vtable_capacity = capacity;
    if (inherited_count != 0) {
        memcpy(type->vtable, parent->vtable, (iron_size)inherited_count * sizeof(iron_vtable_slot_t));
    }
    type->vtable_count = inherited_count;

    for (index = 0; index < type->method_count; index++) {
        iron_runtime_method_t *method = type->methods[index];

        if (method && (method->attrs & IRON_METHOD_VIRTUAL) != 0 && (method->attrs & IRON_METHOD_STATIC) == 0 &&
            !place_virtual_method(type, inherited_count, method)) {
            return IRON_FALSE;
        }
    }
    return for_each_method_impl(type, apply_class_method_impl, NULL);
}

static const iron_interface_map_entry_t *interface_map_entry(const iron_runtime_type_t *type, const iron_runtime_type_t *interface_type)
{
    iron_u32 index;

    for (index = 0; index < type->interface_map_count; index++) {
        if (type->interface_map[index].interface_type == interface_type) {
            return &type->interface_map[index];
        }
    }
    return NULL;
}

/* Adds interface_type and the interfaces it extends, each once, in the order of II.12.2's inheritance/implements tree. */
static iron_bool add_interface(iron_runtime_type_t *type, iron_allocator_t *allocator, iron_runtime_type_t *interface_type, iron_u32 depth)
{
    iron_u32 index;

    if (!interface_type || depth >= IRON_SIGNATURE_MAX_DEPTH) {
        return interface_type != NULL;
    }
    if (!interface_map_entry(type, interface_type)) {
        if (type->interface_map_count == type->interface_map_capacity) {
            iron_u32 capacity = type->interface_map_capacity ? type->interface_map_capacity * 2 : 4;
            iron_interface_map_entry_t *grown;

            grown = (iron_interface_map_entry_t *)iron_realloc(allocator, type->interface_map,
                                                               (iron_size)type->interface_map_capacity * sizeof(iron_interface_map_entry_t),
                                                               (iron_size)capacity * sizeof(iron_interface_map_entry_t));
            if (!grown) {
                return IRON_FALSE;
            }
            type->interface_map = grown;
            type->interface_map_capacity = capacity;
        }
        memset(&type->interface_map[type->interface_map_count], 0, sizeof(iron_interface_map_entry_t));
        type->interface_map[type->interface_map_count++].interface_type = interface_type;
    }
    for (index = 0; index < interface_type->interface_count; index++) {
        if (!add_interface(type, allocator, interface_type->interfaces[index], depth + 1)) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

typedef struct interface_method_search {
    const iron_runtime_method_t *method;
    iron_runtime_method_t *body;
} interface_method_search_t;

static iron_bool find_method_impl_body(iron_runtime_type_t *type, const iron_method_impl_t *impl, void *context)
{
    interface_method_search_t *search = (interface_method_search_t *)context;

    (void)type;
    if (impl->declaration == search->method) {
        search->body = impl->body;
        return IRON_FALSE;
    }
    return IRON_TRUE;
}

static iron_bool lists_interface(const iron_runtime_type_t *type, const iron_runtime_type_t *interface_type)
{
    iron_u32 index;

    for (index = 0; index < type->interface_count; index++) {
        if (type->interfaces[index] == interface_type) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* The slot of a public virtual method with the name and signature of method: among the methods current itself defines
 * (inherited_too false), or among every method of its vtable, inherited ones included. */
static iron_bool find_public_virtual(const iron_runtime_type_t *current, iron_runtime_method_t *method, iron_bool inherited_too, iron_u32 *slot)
{
    iron_u32 index;

    if (!inherited_too) {
        for (index = 0; index < current->method_count; index++) {
            iron_runtime_method_t *candidate = current->methods[index];

            if (candidate && candidate->has_slot && (candidate->attrs & IRON_METHOD_VIRTUAL) != 0 &&
                (candidate->attrs & IRON_METHOD_ACCESS_MASK) == IRON_METHOD_PUBLIC && signatures_match(candidate, method)) {
                *slot = candidate->slot;
                return IRON_TRUE;
            }
        }
        return IRON_FALSE;
    }
    for (index = current->vtable_count; index-- > 0;) {
        iron_runtime_method_t *candidate = current->vtable[index].implementation;

        if ((candidate->attrs & IRON_METHOD_ACCESS_MASK) == IRON_METHOD_PUBLIC && signatures_match(candidate, method)) {
            *slot = index;
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* The method a call of the interface method runs on an instance of type (II.12.2). Walking from type to its bases, the
 * first class with a MethodImpl for the method, or that lists the interface and itself defines a public virtual method
 * of its name and signature, gives the slot; only when no class of the chain implements it does a class that lists the
 * interface take an inherited public virtual method. The implementation is type's method in that slot, so overrides in
 * derived classes apply (II.10.3.4). Otherwise the most specific default implementation among the interfaces of type:
 * the one whose interface extends the interfaces of all the others, none when no such one exists. */
static iron_runtime_method_t *resolve_interface_method(iron_runtime_type_t *type, iron_runtime_type_t *interface_type, iron_runtime_method_t *method)
{
    interface_method_search_t search;
    iron_runtime_type_t *current;
    iron_runtime_method_t *candidates[IRON_DEFAULT_METHOD_CANDIDATES];
    iron_runtime_type_t *candidate_owners[IRON_DEFAULT_METHOD_CANDIDATES];
    iron_u32 candidate_count;
    iron_u32 index;
    iron_u32 pass;

    search.method = method;
    for (pass = 0; pass < 2; pass++) {
        for (current = type; current; current = current->base_type) {
            iron_u32 slot;

            if (pass == 0) {
                search.body = NULL;
                (void)for_each_method_impl(current, find_method_impl_body, &search);
                if (search.body) {
                    return search.body->has_slot && search.body->slot < type->vtable_count ? type->vtable[search.body->slot].implementation : search.body;
                }
            }
            if (lists_interface(current, interface_type) && find_public_virtual(current, method, pass == 1, &slot) && slot < type->vtable_count) {
                return type->vtable[slot].implementation;
            }
        }
    }

    candidate_count = 0;
    if ((method->attrs & IRON_METHOD_ABSTRACT) == 0) {
        candidates[candidate_count] = method;
        candidate_owners[candidate_count++] = interface_type;
    }
    for (index = 0; index < type->interface_map_count && candidate_count < IRON_DEFAULT_METHOD_CANDIDATES; index++) {
        search.body = NULL;
        (void)for_each_method_impl(type->interface_map[index].interface_type, find_method_impl_body, &search);
        if (search.body) {
            candidates[candidate_count] = search.body;
            candidate_owners[candidate_count++] = type->interface_map[index].interface_type;
        }
    }
    for (index = 0; index < candidate_count; index++) {
        iron_u32 other;

        for (other = 0; other < candidate_count; other++) {
            if (other != index && !iron_type_is_assignable_to(candidate_owners[index], candidate_owners[other])) {
                break;
            }
        }
        if (other == candidate_count) {
            return candidates[index];
        }
    }
    return NULL;
}

static iron_bool build_interface_map(iron_runtime_type_t *type)
{
    iron_allocator_t *allocator = type->module && type->module->assembly ? type->module->assembly->allocator : NULL;
    iron_runtime_type_t *parent = type->base_type;
    iron_u32 index;

    if (type->kind == IRON_KIND_INTERFACE) {
        return IRON_TRUE;
    }
    if (!allocator && parent && parent->module && parent->module->assembly) {
        allocator = parent->module->assembly->allocator;
    }
    if (!allocator) {
        return type->interface_count == 0 && (!parent || parent->interface_map_count == 0);
    }
    for (index = 0; parent && index < parent->interface_map_count; index++) {
        if (!add_interface(type, allocator, parent->interface_map[index].interface_type, 0)) {
            return IRON_FALSE;
        }
    }
    for (index = 0; index < type->interface_count; index++) {
        if (!add_interface(type, allocator, type->interfaces[index], 0)) {
            return IRON_FALSE;
        }
    }

    for (index = 0; index < type->interface_map_count; index++) {
        iron_interface_map_entry_t *entry = &type->interface_map[index];
        iron_runtime_type_t *interface_type = entry->interface_type;
        iron_u32 method_index;

        if (!IRON_RESULT_OK(iron_type_load_method_table(interface_type))) {
            return IRON_FALSE;
        }
        if (interface_type->method_count == 0) {
            continue;
        }
        entry->implementations = (iron_runtime_method_t **)iron_alloc(allocator, (iron_size)interface_type->method_count * sizeof(iron_runtime_method_t *));
        if (!entry->implementations) {
            return IRON_FALSE;
        }
        entry->implementation_count = interface_type->method_count;
        for (method_index = 0; method_index < interface_type->method_count; method_index++) {
            iron_runtime_method_t *method = interface_type->methods[method_index];

            entry->implementations[method_index] = method && (method->attrs & IRON_METHOD_VIRTUAL) != 0 ? resolve_interface_method(type, interface_type, method) : NULL;
        }
    }
    return IRON_TRUE;
}

iron_result_t iron_type_load_method_table(iron_runtime_type_t *type)
{
    if (!type) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Null type");
    }
    switch (type->method_table_state) {
        case METHOD_TABLE_BUILT:
            return IRON_SUCCESS;
        case METHOD_TABLE_BUILDING:
            return IRON_ERROR(IRON_ERR_INVALID_TYPE, "The method table of a type depends on itself");
        case METHOD_TABLE_FAILED:
            return IRON_ERROR(IRON_ERR_INVALID_TYPE, "The method table of the type could not be built");
        default:
            break;
    }
    if (type->load_level == IRON_LOAD_FAILED || (type->load_level != IRON_LOAD_COMPLETE && type->kind != IRON_KIND_ARRAY)) {
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "The type has not loaded");
    }

    type->method_table_state = METHOD_TABLE_BUILDING;
    if (!build_vtable(type) || !build_interface_map(type)) {
        type->method_table_state = METHOD_TABLE_FAILED;
        return IRON_ERROR(IRON_ERR_INVALID_TYPE, "The method table of the type could not be built");
    }
    type->method_table_state = METHOD_TABLE_BUILT;
    return IRON_SUCCESS;
}

iron_bool iron_type_method_table_built(const iron_runtime_type_t *type)
{
    return type && type->method_table_state == METHOD_TABLE_BUILT;
}

void iron_type_free_method_table(iron_allocator_t *allocator, iron_runtime_type_t *type)
{
    iron_u32 index;

    if (type->vtable) {
        iron_free(allocator, type->vtable, (iron_size)type->vtable_capacity * sizeof(iron_vtable_slot_t));
    }
    for (index = 0; index < type->interface_map_count; index++) {
        if (type->interface_map[index].implementations) {
            iron_free(allocator, type->interface_map[index].implementations,
                      (iron_size)type->interface_map[index].implementation_count * sizeof(iron_runtime_method_t *));
        }
    }
    if (type->interface_map) {
        iron_free(allocator, type->interface_map, (iron_size)type->interface_map_capacity * sizeof(iron_interface_map_entry_t));
    }
    type->vtable = NULL;
    type->interface_map = NULL;
    type->vtable_count = 0;
    type->interface_map_count = 0;
}

/* The type of the hierarchy of type, or of its interfaces, constructed from definition; NULL when there is none. */
static iron_runtime_type_t *instance_of_definition(iron_runtime_type_t *type, const iron_runtime_type_t *definition)
{
    iron_runtime_type_t *current;
    iron_u32 index;

    for (current = type; current; current = current->base_type) {
        if (current == definition || current->generic_definition == definition) {
            return current;
        }
    }
    for (index = 0; index < type->interface_map_count; index++) {
        if (type->interface_map[index].interface_type->generic_definition == definition) {
            return type->interface_map[index].interface_type;
        }
    }
    return NULL;
}

iron_runtime_method_t *iron_type_find_implementation(iron_runtime_type_t *type, iron_runtime_method_t *method)
{
    iron_runtime_type_t *declaring;
    iron_runtime_type_t *current;
    iron_u32 index;

    if (!type || !method || !method->declaring_type) {
        return NULL;
    }
    if (method->is_generic_instance && method->generic_definition) {
        iron_runtime_method_t *implementation = iron_type_find_implementation(type, method->generic_definition);

        if (!implementation || implementation == method->generic_definition) {
            return implementation ? method : NULL;
        }
        return iron_method_make_generic(type->module ? type->module->assembly->domain : method->declaring_type->module->assembly->domain,
                                        implementation, method->generic_args, method->generic_arg_count);
    }
    if ((method->attrs & IRON_METHOD_VIRTUAL) == 0 ||
        ((method->attrs & IRON_METHOD_STATIC) != 0 && method->declaring_type->kind != IRON_KIND_INTERFACE)) {
        return method;
    }
    if (!IRON_RESULT_OK(iron_type_load_method_table(type))) {
        return NULL;
    }

    declaring = method->declaring_type;
    if (declaring->is_generic_definition && type->kind != IRON_KIND_GENERIC_PARAM) {
        iron_runtime_type_t *instance = instance_of_definition(type, declaring);

        if (instance && instance != declaring) {
            method = method_by_token(instance, method);
            if (!method) {
                return NULL;
            }
            declaring = instance;
        }
    }
    if (!IRON_RESULT_OK(iron_type_load_method_table(declaring)) || !method->has_slot) {
        return NULL;
    }

    if (declaring->kind == IRON_KIND_INTERFACE) {
        const iron_interface_map_entry_t *entry;

        /* II.12.2 invocation: from the exact type to its bases, a class that lists the interface itself, or else one that
         * lists a variance-compatible instance of it, gives the implementation; so a variant match in a derived class
         * comes before an exact one in a base class. Interfaces reached only through other interfaces come last. */
        for (current = type; current; current = current->base_type) {
            entry = NULL;
            if (lists_interface(current, declaring)) {
                entry = interface_map_entry(type, declaring);
            }
            for (index = 0; !entry && index < current->interface_count; index++) {
                iron_runtime_type_t *listed = current->interfaces[index];

                if (listed != declaring && declaring->generic_definition && listed->generic_definition == declaring->generic_definition &&
                    iron_type_is_assignable_to(listed, declaring)) {
                    entry = interface_map_entry(type, listed);
                }
            }
            if (entry) {
                return method->slot < entry->implementation_count ? entry->implementations[method->slot] : NULL;
            }
        }
        entry = interface_map_entry(type, declaring);
        for (index = 0; !entry && declaring->generic_definition && index < type->interface_map_count; index++) {
            if (type->interface_map[index].interface_type->generic_definition == declaring->generic_definition &&
                iron_type_is_assignable_to(type->interface_map[index].interface_type, declaring)) {
                entry = &type->interface_map[index];
            }
        }
        return entry && method->slot < entry->implementation_count ? entry->implementations[method->slot] : NULL;
    }

    for (current = type; current && current != declaring; current = current->base_type) {
    }
    if (!current || method->slot >= type->vtable_count) {
        return NULL;
    }
    return type->vtable[method->slot].implementation;
}
