/*
 * IronNet CLR Interpreter
 * loader.h - Declarations shared by the files of the type loader (src/runtime); not part of the embedding API
 */

#ifndef IRON_RUNTIME_LOADER_H
#define IRON_RUNTIME_LOADER_H

#include "iron/runtime.h"

/* domain.c: the set of live type descriptors, which tells a System.Type handle from other pointers. */
iron_bool iron_domain_register_descriptor(iron_domain_t *domain, iron_runtime_type_t *type);
void iron_domain_unregister_descriptor(iron_domain_t *domain, iron_runtime_type_t *type);

/* well_known.c: recognize marks a corlib type the VM knows (after its name and enclosing type are read); configure
 * then gives a primitive its element type and size. */
void iron_well_known_type_recognize(iron_runtime_type_t *type);
void iron_well_known_type_configure(iron_runtime_type_t *type);

/* constructed_types.c */
void iron_constructed_type_free(iron_domain_t *domain, iron_runtime_type_t *type);
void iron_constructed_types_init(iron_domain_t *domain);
void iron_constructed_types_destroy(iron_domain_t *domain);
/* The generic instance of definition over args, NULL when it was not made yet. */
iron_runtime_type_t *iron_constructed_type_lookup(iron_domain_t *domain, const iron_runtime_type_t *base, iron_runtime_type_t *const *args, iron_u32 arg_count);
/* Makes type, whose generic_definition and generic_args (or element, element_type and rank) are set, the one type of
 * its structure, and registers its descriptor. */
iron_bool iron_constructed_type_publish(iron_domain_t *domain, iron_runtime_type_t *type);

/* signature.c: reading signatures (II.23.2) and resolving them to runtime types in a generic context. */
iron_result_t iron_signature_read_element_type(iron_sig_reader_t *reader, iron_element_type_t *out_element_type);
iron_bool iron_signature_skip_type(iron_sig_reader_t *reader);
iron_bool iron_signature_matches_member_ref(iron_assembly_t *assembly, const iron_member_ref_row_t *member_ref, const iron_runtime_method_t *method);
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

/* method_table.c */
void iron_type_free_method_table(iron_allocator_t *allocator, iron_runtime_type_t *type);

/* properties.c */
iron_runtime_type_t *iron_event_resolve_type(iron_assembly_t *assembly, iron_runtime_type_t *declaring_type, iron_token_t type_token);

#endif /* IRON_RUNTIME_LOADER_H */
