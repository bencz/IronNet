/*
 * IronNet CLR Interpreter
 * loader.h - Declarations shared by the files of the type loader (src/runtime); not part of the embedding API
 */

#ifndef IRON_RUNTIME_LOADER_H
#define IRON_RUNTIME_LOADER_H

#include "iron/runtime.h"

/* assembly.c: the top-level type namespace.name of assembly, the namespace given by its first namespace_length bytes. */
iron_runtime_type_t *iron_assembly_find_type_counted(iron_assembly_t *assembly, const char *namespace_, iron_size namespace_length, const char *name);

/* binding.c: the assembly an AssemblyRef token of assembly binds to (NULL when it does not bind), and a type of
 * assembly by name, following its type forwarders (ExportedType) for up to a few hops. */
iron_assembly_t *iron_assembly_bind_reference(iron_assembly_t *assembly, iron_token_t token);
iron_runtime_type_t *iron_assembly_resolve_type(iron_assembly_t *assembly, const char *namespace_, const char *name, iron_u32 hops);

/* domain.c: makes room for one more type in the domain list *types of *capacity entries, count of them used. */
iron_result_t iron_domain_reserve_type_list(iron_domain_t *domain, iron_runtime_type_t ***types, iron_u32 count, iron_u32 *capacity);

/* domain.c: the set of live type descriptors, which tells a System.Type handle from other pointers. */
iron_bool iron_domain_register_descriptor(iron_domain_t *domain, iron_runtime_type_t *type);
void iron_domain_unregister_descriptor(iron_domain_t *domain, iron_runtime_type_t *type);

/* well_known.c: recognize marks a corlib type the VM knows (after its name and enclosing type are read); configure
 * then gives a primitive its element type and size. */
void iron_well_known_type_recognize(iron_runtime_type_t *type);
void iron_well_known_type_configure(iron_runtime_type_t *type);
/* Whether namespace_.name is the name of the top-level well-known type id: a test on names only, which spares loading
 * a type that cannot be id; the type found must still be checked with iron_type_is_well_known. */
iron_bool iron_well_known_type_has_name(iron_well_known_type_t id, const char *namespace_, const char *name);

/* layout.c: whether the instance layout of type is final (it no longer changes); the collector allocates only types
 * whose layout is, as it takes an object's size from its type. */
iron_bool iron_type_layout_is_final(const iron_runtime_type_t *type);

/* constructed_types.c */
void iron_constructed_type_free(iron_domain_t *domain, iron_runtime_type_t *type);
void iron_constructed_types_init(iron_domain_t *domain);
void iron_constructed_types_destroy(iron_domain_t *domain);
/* The generic instance of definition over args, NULL when it was not made yet. */
iron_runtime_type_t *iron_constructed_type_lookup(iron_domain_t *domain, const iron_runtime_type_t *base, iron_runtime_type_t *const *args, iron_u32 arg_count);
/* Makes type, whose generic_definition and generic_args (or element, element_type and rank) are set, the one type of
 * its structure, and registers its descriptor. */
iron_bool iron_constructed_type_publish(iron_domain_t *domain, iron_runtime_type_t *type);

/* signature.c: reading signatures (II.23.2) and resolving them to runtime types in a generic context. Every walk is
 * bounded by IRON_SIGNATURE_MAX_DEPTH. */

/* Reads the ArrayShape of an ARRAY type (II.23.2.13) and gives its rank: the rank (1 to IRON_ARRAY_MAX_RANK), then
 * NumSizes sizes and NumLoBounds lower bounds, each count at most the rank; IRON_FALSE when the shape is truncated or
 * out of these bounds. */
iron_bool iron_signature_read_array_shape(iron_sig_reader_t *reader, iron_u32 *rank);

/* Reads an element type, skipping the custom modifiers (CMOD_OPT, CMOD_REQD with their type), PINNED and SENTINEL
 * before it. */
iron_result_t iron_signature_read_element_type(iron_sig_reader_t *reader, iron_element_type_t *out_element_type);
iron_bool iron_signature_skip_type(iron_sig_reader_t *reader);
/* Whether the signature of a MemberRef of assembly names method, or field: the same shape, and the same types by
 * identity (names first, then the resolved types), VAR of a TypeSpec parent standing for its argument. */
iron_bool iron_signature_matches_member_ref(iron_assembly_t *assembly, const iron_member_ref_row_t *member_ref, const iron_runtime_method_t *method);
iron_bool iron_signature_matches_field_ref(iron_assembly_t *assembly, const iron_member_ref_row_t *member_ref, const iron_runtime_field_t *field);
iron_runtime_type_t *iron_signature_resolve_type(iron_assembly_t *assembly,
                                                 iron_sig_reader_t *reader,
                                                 iron_runtime_type_t **type_arguments,
                                                 iron_u32 type_argument_count,
                                                 iron_runtime_type_t **method_arguments,
                                                 iron_u32 method_argument_count,
                                                 iron_element_type_t *out_element_type,
                                                 iron_u32 *out_generic_param_index);
iron_runtime_type_t *iron_type_spec_resolve_definition(iron_assembly_t *assembly, iron_token_t token);
iron_runtime_type_t *iron_type_spec_resolve_in_context(iron_assembly_t *assembly,
                                                       iron_token_t token,
                                                       iron_runtime_type_t **type_arguments,
                                                       iron_u32 type_argument_count,
                                                       iron_runtime_type_t **method_arguments,
                                                       iron_u32 method_argument_count);
iron_runtime_type_t *iron_type_spec_resolve(iron_assembly_t *assembly, iron_token_t token, iron_runtime_type_t **type_arguments, iron_u32 type_argument_count);

/* generics.c */
iron_result_t iron_generic_parameters_load(iron_assembly_t *assembly,
                                           iron_token_t owner_token,
                                           iron_runtime_type_t ***out_parameters,
                                           iron_u32 *out_parameter_count);
void iron_generic_parameters_free(iron_allocator_t *allocator, iron_runtime_type_t **parameters, iron_u32 parameter_count);
/* Clones the members of an instance published while its definition was loading, once the definition has loaded;
 * IRON_FALSE when it cannot (the definition is still loading or failed, or cloning failed). */
iron_bool iron_generic_instance_complete(iron_runtime_type_t *instance);

/* methods.c */
void iron_params_free(iron_allocator_t *allocator, iron_runtime_param_t **parameters, iron_u32 parameter_count);
iron_result_t iron_method_load_locals(iron_assembly_t *assembly, iron_runtime_method_t *method);
/* Frees what a method descriptor owns (not the descriptor): token cache, IR (through domain->method_ir_release),
 * parameters, locals, generic parameters, the arguments of a generic method instance, and its body when owns_body
 * (a MethodDef of an assembly; clones and instances share their definition's body). */
void iron_method_release(iron_domain_t *domain, iron_runtime_method_t *method, iron_bool owns_body);

/* method_table.c */
void iron_type_free_method_table(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* member_lists.c: the property and event lists of TypeDefs (PropertyMap, EventMap), through their Ptr tables when
 * the image has them. */
typedef enum iron_member_list_kind {
    IRON_MEMBER_PROPERTIES = 0,
    IRON_MEMBER_EVENTS,
    IRON_MEMBER_LIST_KINDS
} iron_member_list_kind_t;

/* The list indexes [first, end) of the members of the TypeDef type_row; empty when it has none. */
iron_bool iron_member_list_range(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 type_row, iron_u32 *first, iron_u32 *end);
/* The Property or Event row at list_index. */
iron_u32 iron_member_list_row(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 list_index);
/* The TypeDef row whose list holds the Property or Event row member_row; 0 when none does. */
iron_u32 iron_member_owner(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 member_row);

/* The TypeDef rows nested in enclosing_row, in NestedClass row order (rows stays valid while the assembly lives). */
iron_bool iron_nested_type_rows(iron_assembly_t *assembly, iron_u32 enclosing_row, const iron_u32 **rows, iron_u32 *count);

/* fields.c: the field a Field or MemberRef token of module names, a MemberRef with a TypeSpec parent resolved in the
 * generic context given (the field of that instance, so its offset and type are the instance's). */
iron_runtime_field_t *iron_field_resolve_token_in_context(iron_module_t *module,
                                                         iron_token_t token,
                                                         iron_runtime_type_t **type_arguments,
                                                         iron_u32 type_argument_count,
                                                         iron_runtime_type_t **method_arguments,
                                                         iron_u32 method_argument_count);

/* properties.c */
iron_runtime_type_t *iron_event_resolve_type(iron_assembly_t *assembly, iron_runtime_type_t *declaring_type, iron_token_t type_token);

#endif /* IRON_RUNTIME_LOADER_H */
