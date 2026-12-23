/*
 * IronNet CLR Interpreter
 * runtime.h - Runtime type system and object model
 * 
 * Defines runtime representations of:
 * - Types (TypeDef, TypeRef, TypeSpec, generics)
 * - Methods, Fields, Properties, Events
 * - Assemblies and Modules
 * 
 * C11, with compiler-specific code behind portability wrappers
 */

#ifndef IRON_RUNTIME_H
#define IRON_RUNTIME_H

#include "platform.h"
#include "types.h"
#include "forward.h"
#include "memory.h"
#include "metadata.h"
#include "thread.h"

/* ============================================================================
 * Application Domain
 * ============================================================================ */

/* Assembly load callback */
typedef iron_assembly_t *(*iron_assembly_load_fn)(iron_domain_t *domain,
                                                   const char *name,
                                                   void *user_data);

/* Domain configuration */
typedef struct iron_domain_config {
    const char *name;
    const char *base_path;
    const char **assembly_paths;
    iron_u32 assembly_path_count;
    iron_assembly_load_fn load_callback;
    void *load_callback_data;
} iron_domain_config_t;

/* The corlib types the VM knows by identity. Each is recognized when its TypeDef loads from the corlib (the first
 * assembly loaded into the domain), so comparing type->well_known needs no lookup and loads nothing. */
typedef enum iron_well_known_type {
    IRON_WELL_KNOWN_NONE = 0,
    IRON_WELL_KNOWN_OBJECT,
    IRON_WELL_KNOWN_VALUE_TYPE,
    IRON_WELL_KNOWN_ENUM,
    IRON_WELL_KNOWN_STRING,
    IRON_WELL_KNOWN_ARRAY,
    IRON_WELL_KNOWN_DELEGATE,
    IRON_WELL_KNOWN_MULTICAST_DELEGATE,
    IRON_WELL_KNOWN_EXCEPTION,
    IRON_WELL_KNOWN_TYPE,
    IRON_WELL_KNOWN_VOID,
    IRON_WELL_KNOWN_BOOLEAN,
    IRON_WELL_KNOWN_CHAR,
    IRON_WELL_KNOWN_SBYTE,
    IRON_WELL_KNOWN_BYTE,
    IRON_WELL_KNOWN_INT16,
    IRON_WELL_KNOWN_UINT16,
    IRON_WELL_KNOWN_INT32,
    IRON_WELL_KNOWN_UINT32,
    IRON_WELL_KNOWN_INT64,
    IRON_WELL_KNOWN_UINT64,
    IRON_WELL_KNOWN_SINGLE,
    IRON_WELL_KNOWN_DOUBLE,
    IRON_WELL_KNOWN_INTPTR,
    IRON_WELL_KNOWN_UINTPTR,
    IRON_WELL_KNOWN_TYPED_REFERENCE,
    IRON_WELL_KNOWN_NULLABLE,                     /* System.Nullable`1 */
    IRON_WELL_KNOWN_IENUMERABLE_T,                /* System.Collections.Generic.IEnumerable`1 */
    IRON_WELL_KNOWN_ICOLLECTION_T,
    IRON_WELL_KNOWN_ILIST_T,
    IRON_WELL_KNOWN_IREADONLY_COLLECTION_T,
    IRON_WELL_KNOWN_IREADONLY_LIST_T,
    IRON_WELL_KNOWN_IENUMERATOR_T,
    IRON_WELL_KNOWN_ARRAY_ENUMERATOR,             /* System.Array+ArrayEnumerator */
    IRON_WELL_KNOWN_TYPE_INITIALIZATION_EXCEPTION,
    IRON_WELL_KNOWN_FLAGS_ATTRIBUTE,
    IRON_WELL_KNOWN_THREAD_STATIC_ATTRIBUTE,
    IRON_WELL_KNOWN_THREAD,                       /* System.Threading.Thread */
    IRON_WELL_KNOWN_RUNTIME_ASSEMBLY,             /* System.Reflection.RuntimeAssembly */
    IRON_WELL_KNOWN_RUNTIME_METHOD_INFO,
    IRON_WELL_KNOWN_RUNTIME_CONSTRUCTOR_INFO,
    IRON_WELL_KNOWN_RUNTIME_FIELD_INFO,
    IRON_WELL_KNOWN_RUNTIME_PROPERTY_INFO,
    IRON_WELL_KNOWN_RUNTIME_EVENT_INFO,
    IRON_WELL_KNOWN_RUNTIME_PARAMETER_INFO,
    IRON_WELL_KNOWN_METHOD_INFO,
    IRON_WELL_KNOWN_CONSTRUCTOR_INFO,
    IRON_WELL_KNOWN_FIELD_INFO,
    IRON_WELL_KNOWN_PROPERTY_INFO,
    IRON_WELL_KNOWN_EVENT_INFO,
    IRON_WELL_KNOWN_PARAMETER_INFO,
    IRON_WELL_KNOWN_ARGUMENT_OUT_OF_RANGE_EXCEPTION,
    IRON_WELL_KNOWN_ARGUMENT_NULL_EXCEPTION,
    IRON_WELL_KNOWN_NULL_REFERENCE_EXCEPTION,
    IRON_WELL_KNOWN_INDEX_OUT_OF_RANGE_EXCEPTION,
    IRON_WELL_KNOWN_INVALID_CAST_EXCEPTION,
    IRON_WELL_KNOWN_OVERFLOW_EXCEPTION,
    IRON_WELL_KNOWN_DIVIDE_BY_ZERO_EXCEPTION,
    IRON_WELL_KNOWN_ARITHMETIC_EXCEPTION,
    IRON_WELL_KNOWN_OUT_OF_MEMORY_EXCEPTION,
    IRON_WELL_KNOWN_ARRAY_TYPE_MISMATCH_EXCEPTION,
    IRON_WELL_KNOWN_INVALID_PROGRAM_EXCEPTION,
    IRON_WELL_KNOWN_MISSING_METHOD_EXCEPTION,
    IRON_WELL_KNOWN_MISSING_FIELD_EXCEPTION,
    IRON_WELL_KNOWN_TYPE_LOAD_EXCEPTION,
    IRON_WELL_KNOWN_RANK_EXCEPTION,
    IRON_WELL_KNOWN_ARGUMENT_EXCEPTION,
    IRON_WELL_KNOWN_PLATFORM_NOT_SUPPORTED_EXCEPTION,
    IRON_WELL_KNOWN_COUNT
} iron_well_known_type_t;

/* Frees method->ir; set on the domain by the execution core. Called when the loader frees a method descriptor that
 * has one, possibly after the execution context is destroyed, so it uses only the domain's allocator. */
typedef void (*iron_method_ir_release_fn)(iron_runtime_method_t *method);

/* Application domain - isolation boundary */
struct iron_domain {
    iron_allocator_t *allocator;
    
    /* Domain info */
    const char *name;
    const char *base_path;
    
    /* Loaded assemblies */
    iron_assembly_t **assemblies;
    iron_u32 assembly_count;
    iron_u32 assembly_capacity;
    
    /* Type caches */
    iron_hashmap_t type_cache;        /* Full name -> TypeDef, for iron_domain_find_type */
    iron_hashmap_t constructed_types; /* Structural key -> generic instance, array, pointer or byref (constructed_types.c) */
    iron_pointer_set_t type_descriptors;  /* the live type descriptors, the System.Type objects (H10) */
    iron_hashmap_t generic_method_cache; /* Generic method instantiation cache */
    
    /* String interner */
    iron_interner_t interner;
    
    /* Assembly resolution */
    const char **assembly_paths;
    iron_u32 assembly_path_count;
    iron_assembly_load_fn load_callback;
    void *load_callback_data;
    
    /* The corlib: the first assembly loaded, and the types of it the VM knows (indexed by iron_well_known_type_t) */
    iron_assembly_t *corlib;
    iron_runtime_type_t *well_known_types[IRON_WELL_KNOWN_COUNT];

    /* The one execution context running code of this domain. Statics, type initializer results and the per-method
     * caches (strings of ldstr among them) hold objects of that context's heap, so a domain serves one context. */
    iron_exec_context_t *exec_context;
    iron_method_ir_release_fn method_ir_release;

    /* Guards the type initializer state of every type (static_initializing, static_initialized, static_init_thread,
     * static_init_exception) for threads that wait without the execution lock; type_init_done is broadcast when an
     * initializer ends (statics.c). */
    iron_mutex_t type_init_lock;
    iron_cond_t type_init_done;

    /* The types with [ThreadStatic] fields, indexed by their thread_static_slot: the block of each thread's
     * iron_thread_statics_t at that index holds that type's thread statics (statics.c). Grown under the execution
     * lock. */
    iron_runtime_type_t **thread_static_types;
    iron_u32 thread_static_type_count;
    iron_u32 thread_static_type_capacity;

    /* The types whose static data may hold references (iron_gc_statics_have_references), added when it is allocated:
     * the collector scans these statics and no others (statics.c, gc.c). Grown under the execution lock. */
    iron_runtime_type_t **static_root_types;
    iron_u32 static_root_type_count;
    iron_u32 static_root_type_capacity;

    /* The types whose descriptor, used as their System.Type object, has a monitor (lock (typeof(T))): the monitors are
     * destroyed with the execution context (monitor.c). Grown under the context's thread_lock. */
    iron_runtime_type_t **monitored_types;
    iron_u32 monitored_type_count;
    iron_u32 monitored_type_capacity;
};

/* Domain API */
IRON_API iron_result_t iron_domain_create(iron_domain_t **out_domain,
                                           const iron_domain_config_t *config,
                                           iron_allocator_t *alloc);
IRON_API void iron_domain_destroy(iron_domain_t *domain);
IRON_API void iron_domain_add_search_path(iron_domain_t *domain, const char *path);
IRON_API iron_result_t iron_domain_load_assembly(iron_domain_t *domain,
                                                  const char *path,
                                                  iron_assembly_t **out_assembly);

IRON_API iron_result_t iron_domain_load_assembly_memory(iron_domain_t *domain,
                                                         const iron_u8 *data,
                                                         iron_size size,
                                                         iron_assembly_t **out_assembly);
IRON_API iron_assembly_t *iron_domain_find_assembly(iron_domain_t *domain,
                                                     const char *name);
IRON_API iron_runtime_type_t *iron_domain_find_type(iron_domain_t *domain,
                                                     const char *full_name);
/* Whether pointer is a live type descriptor of domain, that is a System.Type object (review/gc-memory.md H10). Inline:
 * callvirt, casts and monitors test managed references with it. */
static inline iron_bool iron_domain_is_type_descriptor(const iron_domain_t *domain, const void *pointer)
{
    return domain && iron_pointer_set_contains(&domain->type_descriptors, pointer);
}
/* Binds ctx as the domain's execution context; IRON_FALSE when another context is bound already. */
IRON_API iron_bool iron_domain_bind_context(iron_domain_t *domain, iron_exec_context_t *ctx);
/* Releases the binding of ctx, when it is the bound context. */
IRON_API void iron_domain_unbind_context(iron_domain_t *domain, iron_exec_context_t *ctx);
/* The well-known type id of the corlib, loading it on first request; NULL when the corlib does not define it. */
IRON_API iron_runtime_type_t *iron_domain_well_known_type(iron_domain_t *domain, iron_well_known_type_t id);
/* Whether the CustomAttribute rows (II.22.10) of parent, a token of module, include an attribute of the well-known
 * type id. Only an attribute type with id's name is resolved, so the parent's other attributes load nothing. */
IRON_API iron_bool iron_has_well_known_attribute(iron_module_t *module, iron_token_t parent, iron_well_known_type_t id);
/* The corlib type an element type names in a signature (System.Int32 for IRON_TYPE_I4, ...); NULL for other kinds. */
IRON_API iron_runtime_type_t *iron_domain_primitive_type(iron_domain_t *domain, iron_element_type_t element_type);

/* ============================================================================
 * Assembly
 * ============================================================================ */

struct iron_assembly {
    iron_domain_t *domain;
    iron_allocator_t *allocator;
    
    /* PE image and metadata */
    iron_pe_image_t image;
    iron_metadata_t metadata;
    
    /* Assembly info */
    const char *name;
    const char *location;
    const char *culture;
    iron_u16 major_version;
    iron_u16 minor_version;
    iron_u16 build_number;
    iron_u16 revision_number;
    iron_u32 flags;
    const iron_u8 *public_key;
    iron_u32 public_key_size;
    void *managed_object;
    
    /* Modules */
    iron_module_t *module;  /* Main module */
    
    /* Metadata object caches */
    iron_runtime_type_t *types;
    iron_u32 type_count;
    iron_runtime_method_t *methods;
    iron_u32 method_count;

    /* The assemblies the AssemblyRef rows bind to (index = row - 1), bound on first use, and each row's binding state;
     * one allocation holds both (binding.c) */
    iron_assembly_t **references;
    iron_u8 *reference_states;
    iron_u32 reference_count;

    /* The PropertyMap and EventMap row of each TypeDef, read on first use; indexed by iron_member_list_kind_t
     * (member_lists.c) */
    iron_u32 *member_maps[2];
    /* The TypeDef rows nested in each TypeDef: nested_rows[nested_starts[t] .. nested_starts[t + 1]) (member_lists.c) */
    iron_u32 *nested_starts;
    iron_u32 *nested_rows;

    /* Top-level TypeDef rows by namespace and name, built on the first lookup (assembly.c) */
    iron_hashmap_t type_names;
    iron_bool type_names_built;

    /* Resolved TypeRef rows (index = row - 1), filled on first resolution under the execution lock */
    iron_runtime_type_t **type_ref_cache;
    iron_u32 type_ref_cache_count;
    iron_runtime_field_t *fields;
    iron_u32 field_count;
    iron_runtime_property_t *properties;
    iron_u32 property_count;
    iron_runtime_event_t *events;
    iron_u32 event_count;
    
    /* Entry point */
    iron_runtime_method_t *entry_point;
};

/* Assembly API */
IRON_API iron_result_t iron_assembly_load(iron_assembly_t **out_assembly,
                                           iron_domain_t *domain,
                                           const char *path);
IRON_API iron_result_t iron_assembly_load_memory(iron_assembly_t **out_assembly,
                                                  iron_domain_t *domain,
                                                  const iron_u8 *data,
                                                  iron_size size);
IRON_API void iron_assembly_free(iron_assembly_t *assembly);
/* The top-level type namespace_.name that assembly defines, or forwards to another assembly (ExportedType); NULL when
 * neither. Loads only the type found. */
IRON_API iron_runtime_type_t *iron_assembly_find_type(iron_assembly_t *assembly,
                                                       const char *namespace_,
                                                       const char *name);
IRON_API iron_runtime_method_t *iron_assembly_get_entry_point(iron_assembly_t *assembly);

/* The size of a public key token (II.6.2.1.3). */
#define IRON_PUBLIC_KEY_TOKEN_SIZE 8u

/* An assembly identity to bind (II.6.2.1), as .NET's binder compares it: the name of an AssemblyRef row, or one a
 * program asks for by display name (Assembly.Load). A NULL, empty or "neutral" culture is the neutral culture; the
 * version is checked when has_version is set, components a display name leaves out given as 0. The binder does not
 * compare public key tokens, so the identity has none. */
typedef struct iron_assembly_name {
    const char *name;
    const char *culture;
    iron_u16 version[4];                  /* major, minor, build, revision */
    iron_bool has_version;
} iron_assembly_name_t;

/* The public key token of the size bytes of public_key (a strong-name key blob, II.6.2.1.3): the last 8 bytes of its
 * SHA-1 hash, in reverse order. */
IRON_API void iron_public_key_token(const iron_u8 *public_key, iron_size size, iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE]);
/* The public key token of a strong-named assembly (iron_public_key_token of its public key); IRON_FALSE when the
 * assembly has no public key. */
IRON_API iron_bool iron_assembly_get_public_key_token(const iron_assembly_t *assembly, iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE]);
/* Whether assembly satisfies wanted as .NET's binder decides: the same name (without case) and culture, and a version
 * at least the one asked for; the public key token is not compared. */
IRON_API iron_bool iron_assembly_matches_name(const iron_assembly_t *assembly, const iron_assembly_name_t *wanted);
/* The assembly wanted binds to: one already loaded into domain with that name, the corlib for the contract facades
 * (mscorlib, netstandard, System.Runtime, System.Private.CoreLib), else <name>.dll loaded from the directory of
 * requesting (when not NULL), the application directory or a search path, else the domain's load callback. NULL when
 * none is found or the one found does not match wanted. */
IRON_API iron_assembly_t *iron_domain_bind_assembly(iron_domain_t *domain, const iron_assembly_name_t *wanted, const iron_assembly_t *requesting);
IRON_API iron_runtime_method_t *iron_resolve_method_token(iron_assembly_t *assembly, iron_token_t token);

/* ============================================================================
 * Module
 * ============================================================================ */

struct iron_module {
    iron_assembly_t *assembly;
    
    /* Module info */
    const char *name;
    iron_u8 mvid[IRON_METADATA_GUID_SIZE];  /* Module version ID (GUID) */
    
    /* Types defined in this module */
    iron_runtime_type_t **types;
    iron_u32 type_count;
};

/* ============================================================================
 * Runtime Type
 * ============================================================================ */

/* Type kind */
typedef enum iron_type_kind {
    IRON_KIND_CLASS,
    IRON_KIND_VALUETYPE,
    IRON_KIND_INTERFACE,
    IRON_KIND_ENUM,
    IRON_KIND_DELEGATE,
    IRON_KIND_ARRAY,
    IRON_KIND_POINTER,
    IRON_KIND_BYREF,
    IRON_KIND_GENERIC_PARAM,
    IRON_KIND_GENERIC_INST,
    IRON_KIND_FNPTR
} iron_type_kind_t;

/* How far a TypeDef or generic instance has loaded (type_loader.c). Each level is reached once, in order; a type found
 * while it loads (a field or signature naming a type further up the call stack) is used at the level it has. */
typedef enum iron_load_level {
    IRON_LOAD_NONE = 0,          /* not read yet */
    IRON_LOAD_IDENTITY,          /* names, generic parameters and enclosing type known: safe to reference */
    IRON_LOAD_HIERARCHY,         /* base type, kind and interfaces known: casts and constraint checks can use it */
    IRON_LOAD_COMPLETE,          /* members and instance layout known */
    IRON_LOAD_FAILED             /* the load failed and is not retried; resolution returns NULL */
} iron_load_level_t;

/* The deepest nesting of generic instances IronNet constructs (List<List<int>> nests 2): a bound on the expanding
 * instantiations II.9.2 forbids. */
#define IRON_GENERIC_MAX_NESTING 64u

/* The largest array rank IronNet constructs; .NET has the same limit. */
#define IRON_ARRAY_MAX_RANK 32u

/* A slot of a method table (II.10.3): the virtual method that introduced it and the one a call through it runs. */
typedef struct iron_vtable_slot {
    iron_runtime_method_t *declaration;
    iron_runtime_method_t *implementation;
} iron_vtable_slot_t;

/* The implementations of one interface's methods for a type (II.12.2), indexed by the interface method's slot. */
typedef struct iron_interface_map_entry {
    iron_runtime_type_t *interface_type;
    iron_runtime_method_t **implementations;  /* NULL entries: no implementation (abstract, or ambiguous defaults) */
    iron_u32 implementation_count;
} iron_interface_map_entry_t;

/* Runtime type structure */
struct iron_runtime_type {
    
    /* Identity */
    iron_token_t token;
    iron_module_t *module;
    
    /* Names (interned) */
    const char *name;
    const char *namespace_;
    const char *full_name;
    
    /* Type info */
    iron_type_kind_t kind;
    iron_u32 attrs;
    iron_element_type_t element_type;
    iron_u8 well_known;                   /* iron_well_known_type_t of a corlib type the VM knows, otherwise NONE */
    iron_u8 load_level;                   /* iron_load_level_t */
    iron_bool loading;                    /* set while the next level loads, under the execution lock */
    iron_bool constraints_pending;        /* a generic instance whose constraints are not checked yet (generics.c) */
    
    /* Layout */
    iron_u32 instance_size;
    iron_u32 alignment;
    iron_u32 packing_size;
    iron_u32 metadata_size;
    iron_bool layout_computed;
    iron_bool layout_in_progress;         /* set while its instance layout is computed, under the execution lock */
    
    /* Hierarchy */
    iron_runtime_type_t *base_type;
    iron_runtime_type_t **interfaces;
    iron_u32 interface_count;
    iron_runtime_type_t *declaring_type;  /* For nested types */
    iron_runtime_type_t *element;         /* For arrays, pointers, byrefs */
    iron_runtime_type_t *szarray_type;    /* The vector, pointer and byref types of this type, once made; set under the */
    iron_runtime_type_t *pointer_type;    /* execution lock (constructed_types.c) */
    iron_runtime_type_t *byref_type;
    iron_u32 array_rank;                  /* Zero for non-arrays */
    
    /* Members */
    iron_runtime_field_t **fields;
    iron_u32 field_count;
    iron_runtime_method_t **methods;
    iron_u32 method_count;
    iron_runtime_property_t **properties;
    iron_u32 property_count;
    iron_runtime_event_t **events;
    iron_u32 event_count;
    iron_runtime_type_t **nested_types;
    iron_u32 nested_type_count;
    
    /* Generics */
    iron_bool is_generic_definition;
    iron_bool is_generic_instance;
    iron_runtime_type_t **generic_params;
    iron_u32 generic_param_count;
    iron_runtime_type_t *generic_definition;  /* For instantiated types */
    iron_runtime_type_t **generic_args;       /* For instantiated types */
    iron_u32 generic_arg_count;
    iron_u32 generic_parameter_position;
    iron_runtime_method_t *declaring_method;  /* For method generic parameters */
    
    /* The implementation of each virtual or interface method called on instances of this type, found once
     * (exec.c, find_virtual_implementation). */
    iron_token_cache_t *dispatch_cache;

    /* Method table and interface map, built on first use by iron_type_load_method_table (method_table.c). The vtable
     * starts with the base type's slots; interface_map lists every interface the type implements, inherited ones too. */
    iron_vtable_slot_t *vtable;
    iron_u32 vtable_count;
    iron_u32 vtable_capacity;
    iron_interface_map_entry_t *interface_map;
    iron_u32 interface_map_count;
    iron_u32 interface_map_capacity;
    iron_u8 method_table_state;
    
    /* The reference slots and finalizer of instances, built by the collector on first use (gc.c) */
    struct iron_gc_descriptor *gc_descriptor;
    /* The reference slots of the statics, built by the collector when they are laid out (gc.c, statics.c) */
    struct iron_gc_statics_descriptor *gc_statics_descriptor;

    /* Static fields storage, laid out on the first static access (statics.c) */
    void *static_data;
    iron_u32 static_data_size;
    iron_u32 thread_static_size;          /* bytes of each thread's block of the [ThreadStatic] fields; 0: none */
    iron_u32 thread_static_slot;          /* the index of that block in iron_thread_statics_t, when the size is not 0 */
    iron_bool static_layout_computed;     /* unset while a static field's value type cannot be laid out: retried */
    iron_bool static_initializing;
    iron_bool static_initialized;
    iron_thread_context_t *static_init_thread;   /* the thread running the type initializer, while static_initializing */
    struct iron_gc_handle *static_init_exception; /* the TypeInitializationException of a failed initializer, rethrown */
    
    /* Type initializer (.cctor) */
    iron_runtime_method_t *type_initializer;

    /* The monitor of lock (typeof(T)): a descriptor used as its System.Type object has no object header to hold it
     * (monitor.c; review/gc-memory.md H10). Read and written under the context's thread_lock. */
    void *monitor;
};

/* Type API */
/* Whether type is the corlib type id (a generic definition for the generic ids: test type->generic_definition). */
static inline iron_bool iron_type_is_well_known(const iron_runtime_type_t *type, iron_well_known_type_t id)
{
    return type && type->well_known == (iron_u8)id;
}

IRON_API iron_runtime_type_t *iron_type_nullable_argument(const iron_runtime_type_t *type);
IRON_API iron_bool iron_type_nullable_layout(iron_runtime_type_t *type, iron_u32 *has_value_offset, iron_u32 *value_offset);
IRON_API iron_runtime_type_t *iron_type_resolve_token(iron_module_t *module,
                                                       iron_token_t token);
IRON_API iron_runtime_type_t *iron_type_make_array(iron_domain_t *domain,
                                                    iron_runtime_type_t *element,
                                                    iron_u32 rank);
IRON_API iron_runtime_type_t *iron_type_make_mdarray(iron_domain_t *domain,
                                                      iron_runtime_type_t *element,
                                                      iron_u32 rank);
IRON_API iron_runtime_type_t *iron_type_make_pointer(iron_domain_t *domain,
                                                      iron_runtime_type_t *element);
IRON_API iron_runtime_type_t *iron_type_make_byref(iron_domain_t *domain,
                                                    iron_runtime_type_t *element);
IRON_API iron_runtime_type_t *iron_type_make_generic(iron_domain_t *domain,
                                                      iron_runtime_type_t *definition,
                                                      iron_runtime_type_t **args,
                                                      iron_u32 arg_count);
IRON_API iron_result_t iron_type_validate_generic_arguments(iron_runtime_type_t *definition,
                                                             iron_runtime_type_t **args,
                                                             iron_u32 arg_count);
IRON_API iron_result_t iron_generic_parameter_get_constraints(iron_runtime_type_t *parameter,
                                                               iron_allocator_t *allocator,
                                                               iron_runtime_type_t ***constraints,
                                                               iron_u32 *constraint_count);
IRON_API iron_bool iron_type_is_managed_reference(const iron_runtime_type_t *type);
IRON_API iron_bool iron_type_is_assignable_to(iron_runtime_type_t *source, iron_runtime_type_t *target);
/* Whether definition is one of the generic interfaces a vector implements (I.8.7.1, II.14.2): IEnumerable`1,
 * ICollection`1, IList`1, IReadOnlyCollection`1, IReadOnlyList`1. */
IRON_API iron_bool iron_type_is_array_generic_interface(const iron_runtime_type_t *definition);
/* Builds the method table and interface map of type (and of its bases and interfaces) once; later calls return the
 * first result. Fails for a type that did not load and for invalid overrides (a final method overridden). */
IRON_API iron_result_t iron_type_load_method_table(iron_runtime_type_t *type);
/* Whether the method table of type is built (iron_type_load_method_table succeeded); reads only, loads nothing. */
IRON_API iron_bool iron_type_method_table_built(const iron_runtime_type_t *type);
/* The method a callvirt of method runs on an instance whose exact type is type (III.4.2, II.10.3, II.12.2): the
 * method itself when it is not virtual (or a static method of a class); for a virtual class method, type's method in its
 * slot; for an interface method, walking from type to its bases, the implementation of the first class that lists the
 * interface, or else a variance-compatible instance of it, then of interfaces reached only through other interfaces,
 * then the most specific default interface method; static virtual members of interfaces resolve the same way. A generic
 * method instance gives the implementation instantiated over the same method arguments. NULL when type does not derive
 * from or implement the method's declaring type, when the method has no implementation (abstract, ambiguous defaults),
 * or for interface methods of a vector's generic interfaces (iron_type_is_array_generic_interface), which arrays
 * implement through the VM's array bridges. */
IRON_API iron_runtime_method_t *iron_type_find_implementation(iron_runtime_type_t *type, iron_runtime_method_t *method);
IRON_API iron_bool iron_type_contains_generic_parameters(const iron_runtime_type_t *type);
IRON_API iron_runtime_type_t *iron_field_resolve_deferred_type(iron_runtime_field_t *field);
IRON_API iron_size iron_type_storage_size(const iron_runtime_type_t *type);
/* A stack buffer that holds most type names; longer ones move to the heap (iron_sb_init_buffer). */
#define IRON_TYPE_NAME_BUFFER_SIZE 256

/* How iron_type_append_name writes a nested type. */
typedef enum iron_type_name_style {
    IRON_TYPE_NAME_TO_STRING,   /* Type.ToString(): enclosing types joined by '+' (System.Collections.Generic.List`1+Enumerator) */
    IRON_TYPE_NAME_CAST         /* InvalidCastException messages: a nested type by its own name only (Enumerator), in
                                 * the outermost name and its element types; generic arguments as Type.ToString */
} iron_type_name_style_t;

/* Appends the name of type as .NET writes it: namespace and name, generic arguments in brackets
 * (System.Collections.Generic.List`1[System.Int32]), "[]", "[,]", "*" and "&" suffixes; nested types per style. */
IRON_API void iron_type_append_name(iron_string_builder_t *builder, const iron_runtime_type_t *type, iron_type_name_style_t style);
IRON_API iron_result_t iron_type_compute_layout(iron_runtime_type_t *type);
IRON_API iron_result_t iron_type_init_static(iron_runtime_type_t *type,
                                              struct iron_exec_context *ctx);

/* What an instruction does to a type, for the type initializer triggers of I.8.9.5. */
typedef enum iron_type_init_trigger {
    IRON_TYPE_INIT_STATIC_FIELD,      /* ldsfld, ldsflda, stsfld */
    IRON_TYPE_INIT_STATIC_METHOD,     /* call of a static method */
    IRON_TYPE_INIT_INSTANCE_METHOD,   /* call of an instance or virtual method */
    IRON_TYPE_INIT_CONSTRUCTOR        /* newobj, or call of a constructor */
} iron_type_init_trigger_t;

/* Whether trigger must run the initializer of type first (I.8.9.5): a static field access always does; without
 * beforefieldinit, so do static methods and constructors, and instance methods of a value type. Then call
 * iron_type_init_static. */
static inline iron_bool iron_type_init_required(const iron_runtime_type_t *type, iron_type_init_trigger_t trigger)
{
    if (!type || type->static_initialized) {
        return IRON_FALSE;
    }
    if (trigger == IRON_TYPE_INIT_STATIC_FIELD) {
        return IRON_TRUE;
    }
    if ((type->attrs & IRON_TYPE_BEFORE_FIELD_INIT) != 0) {
        return IRON_FALSE;
    }
    return trigger != IRON_TYPE_INIT_INSTANCE_METHOD || type->kind == IRON_KIND_VALUETYPE || type->kind == IRON_KIND_ENUM;
}
IRON_API iron_runtime_method_t *iron_type_find_method(iron_runtime_type_t *type,
                                                       const char *name);
IRON_API iron_runtime_field_t *iron_type_find_instance_field(iron_runtime_type_t *type,
                                                              const char *name);

/* ============================================================================
 * Runtime Method
 * ============================================================================ */

/* Method kind */
typedef enum iron_method_kind {
    IRON_METHOD_NORMAL,
    IRON_METHOD_CONSTRUCTOR,
    IRON_METHOD_STATIC_CONSTRUCTOR,
    IRON_METHOD_PROPERTY_GET,
    IRON_METHOD_PROPERTY_SET,
    IRON_METHOD_EVENT_ADD,
    IRON_METHOD_EVENT_REMOVE,
    IRON_METHOD_EVENT_RAISE,
    IRON_METHOD_OPERATOR
} iron_method_kind_t;

/* Native implementation of a method marked InternalCall; the managed arguments, including `this`, are in args. */
typedef iron_result_t (*iron_internal_call_fn)(
    iron_exec_context_t *ctx,
    iron_stack_value_t *args,
    iron_u32 arg_count,
    iron_stack_value_t *result
);

/* How a call reaches a method, worked out once from its declaring type and name (exec.c, method_call_flags). */
#define IRON_CALL_FLAG_CLASSIFIED      0x01u
#define IRON_CALL_FLAG_DELEGATE_CTOR   0x02u   /* constructor of a delegate type: the VM binds target and method */
#define IRON_CALL_FLAG_DELEGATE_INVOKE 0x04u   /* Invoke of a delegate type: the VM calls the bound method */
#define IRON_CALL_FLAG_STRING_CTOR     0x08u   /* constructor of System.String: returns the new string */

struct iron_runtime_method {
    
    /* Identity */
    iron_token_t token;
    iron_runtime_type_t *declaring_type;

    /* Tokens of the body resolved for this method's generic context (src/runtime/token_cache.h) */
    iron_token_cache_t *token_cache;

    /* The method translated by the execution core; NULL until translated. Owned by the execution core, which frees it
     * through domain->method_ir_release when the loader frees the method. */
    struct iron_ir_method *ir;
    
    /* Name (interned) */
    const char *name;
    
    /* Attributes */
    iron_u16 attrs;
    iron_u16 impl_attrs;
    iron_method_kind_t kind;
    
    /* Signature */
    iron_call_conv_t calling_convention;
    iron_runtime_type_t *return_type;
    iron_runtime_param_t **params;
    iron_u32 param_count;
    iron_bool signature_loading;
    iron_bool signature_loaded;
    
    /* Generics */
    iron_bool is_generic_definition;
    iron_bool is_generic_instance;
    iron_runtime_type_t **generic_params;
    iron_u32 generic_param_count;
    iron_runtime_method_t *generic_definition;
    iron_runtime_type_t **generic_args;
    iron_u32 generic_arg_count;
    
    /* IL code */
    iron_method_body_t *body;
    
    /* Local variables */
    iron_runtime_type_t **locals;
    iron_u32 local_count;
    
    /* Internal call (for runtime-implemented methods) */
    iron_bool is_internal_call;
    iron_internal_call_fn internal_call;     /* bound on first use (iron_lookup_internal_call) */
    iron_u8 call_flags;                      /* IRON_CALL_FLAG_*, classified on first call (exec.c) */

    /* The method's slot, once its declaring type's method table is built: a vtable index for a virtual class method,
     * the position among the interface's methods for an interface method (method_table.c). */
    iron_bool has_slot;
    iron_u32 slot;
    
    /* PInvoke info */
    const char *pinvoke_module;
    const char *pinvoke_name;
    iron_u16 pinvoke_flags;
};

/* Method API */
IRON_API iron_runtime_method_t *iron_method_resolve_token(iron_module_t *module,
                                                           iron_token_t token);
IRON_API iron_runtime_method_t *iron_method_make_generic(iron_domain_t *domain,
                                                          iron_runtime_method_t *definition,
                                                          iron_runtime_type_t **args,
                                                          iron_u32 arg_count);
IRON_API iron_result_t iron_method_validate_generic_arguments(iron_runtime_method_t *definition,
                                                               iron_runtime_type_t **args,
                                                               iron_u32 arg_count);
IRON_API iron_result_t iron_method_load_signature(iron_runtime_method_t *method);
IRON_API iron_result_t iron_method_load_body(iron_runtime_method_t *method);

/* ============================================================================
 * Runtime Field
 * ============================================================================ */

struct iron_runtime_field {
    /* Identity */
    iron_token_t token;
    iron_runtime_type_t *declaring_type;
    
    /* Name (interned) */
    const char *name;
    
    /* Attributes */
    iron_u16 attrs;
    
    /* Type. field_type is NULL while field_type_deferred is set: read it through iron_field_get_type. */
    iron_runtime_type_t *field_type;
    iron_element_type_t element_type;
    iron_u32 generic_param_index;
    iron_bool field_type_deferred;
    iron_bool thread_static;  /* a static field marked [ThreadStatic]: one copy per thread (fields.c) */
    
    /* Layout */
    iron_u32 offset;  /* Offset in the instance, the type's static data, or each thread's block of thread statics */
    iron_u32 size;
    
    /* Constant value (for literal fields) */
    iron_bool has_constant;
    iron_element_type_t constant_type;
    iron_value_t constant_value;
    const iron_u8 *constant_data;
    iron_u32 constant_data_size;
    
    /* RVA data (for fields with RVA) */
    const iron_u8 *rva_data;
    iron_u32 rva_size;
};

/* The type of field; a deferred generic class type (see field_type_deferred) is instantiated here on first use. */
static inline iron_runtime_type_t *iron_field_get_type(iron_runtime_field_t *field)
{
    return field->field_type_deferred ? iron_field_resolve_deferred_type(field) : field->field_type;
}

/* Whether field is a static field with one copy per thread (System.ThreadStaticAttribute): its address comes from
 * iron_field_get_thread_static_address, never from iron_field_get_address. */
static inline iron_bool iron_field_is_thread_static(const iron_runtime_field_t *field)
{
    return field->thread_static;
}

/* Whether field is a static field stored in its type's static data or a thread's block: not a literal, which has no
 * storage (II.22.15), and not one with an RVA, which lives in the image (II.16.3.2). */
static inline iron_bool iron_field_has_static_storage(const iron_runtime_field_t *field)
{
    return (field->attrs & IRON_FIELD_STATIC) != 0 && (field->attrs & (IRON_FIELD_LITERAL | IRON_FIELD_HAS_FIELD_RVA)) == 0;
}

/* Field API */
IRON_API iron_runtime_field_t *iron_field_resolve_token(iron_module_t *module,
                                                         iron_token_t token);
/* The storage of field: in instance for an instance field, in the type's static data or the image (RVA) for a static
 * one. NULL for a thread-static field, and when the storage is not available (layout pending, allocation failure). */
IRON_API void *iron_field_get_address(iron_runtime_field_t *field, void *instance);

/* A thread's copies of the [ThreadStatic] fields: blocks[slot] holds the fields of the type whose thread_static_slot
 * is slot (domain->thread_static_types), zeroed when allocated on the thread's first access; NULL entries are blocks
 * not allocated yet. Owned by the type loader (statics.c) and reached through iron_thread_context_t.thread_statics. */
typedef struct iron_thread_statics {
    void **blocks;
    iron_u32 count;
} iron_thread_statics_t;

/* The storage of the thread-static field for thread: the field's offset in thread's block for the field's type,
 * allocated zeroed on first access. No type initializer runs per thread: the caller triggers the type's initializer
 * once, as for any static field. NULL when field is not thread static, when its type's static layout is pending, or
 * when the block cannot be allocated (the caller raises OutOfMemoryException). Called under the execution lock. */
IRON_API void *iron_field_get_thread_static_address(iron_runtime_field_t *field, iron_thread_context_t *thread);

/* Frees thread's blocks of thread statics and clears thread->thread_statics; safe to call more than once. Called when a
 * thread context is destroyed, while the domain and its types are alive. */
IRON_API void iron_thread_statics_release(iron_domain_t *domain, iron_thread_context_t *thread);

/* ============================================================================
 * Runtime Parameter
 * ============================================================================ */

struct iron_runtime_param {
    /* Identity */
    iron_token_t token;
    iron_runtime_method_t *method;
    
    /* Name (interned) */
    const char *name;
    
    /* Info */
    iron_u16 attrs;
    iron_u16 sequence;
    iron_runtime_type_t *param_type;
    
    /* Default value */
    iron_bool has_default;
    iron_element_type_t default_type;
    iron_value_t default_value;
    const iron_u8 *default_data;
    iron_u32 default_data_size;
};

/* ============================================================================
 * Runtime Property
 * ============================================================================ */

struct iron_runtime_property {
    /* Identity */
    iron_token_t token;
    iron_runtime_type_t *declaring_type;
    
    /* Name (interned) */
    const char *name;
    
    /* Attributes */
    iron_u16 attrs;
    
    /* Type */
    iron_runtime_type_t *property_type;
    iron_bool signature_loading;
    iron_bool signature_loaded;
    
    /* Accessors */
    iron_runtime_method_t *getter;
    iron_runtime_method_t *setter;
    
    /* Indexer parameters */
    iron_runtime_param_t **index_params;
    iron_u32 index_param_count;
};

IRON_API iron_runtime_property_t *iron_property_resolve_token(iron_module_t *module, iron_token_t token);
IRON_API iron_result_t iron_property_load_signature(iron_runtime_property_t *property);

/* ============================================================================
 * Runtime Event
 * ============================================================================ */

struct iron_runtime_event {
    /* Identity */
    iron_token_t token;
    iron_runtime_type_t *declaring_type;
    
    /* Name (interned) */
    const char *name;
    
    /* Attributes */
    iron_u16 attrs;
    
    /* Type */
    iron_runtime_type_t *event_type;
    iron_token_t event_type_token;
    
    /* Accessors */
    iron_runtime_method_t *add_method;
    iron_runtime_method_t *remove_method;
    iron_runtime_method_t *raise_method;
};

IRON_API iron_runtime_event_t *iron_event_resolve_token(iron_module_t *module, iron_token_t token);

/* ============================================================================
 * Generic Instantiation Cache
 * ============================================================================ */

struct iron_generic_method_inst {
    iron_runtime_method_t *definition;
    iron_runtime_type_t **args;
    iron_u32 arg_count;
};

#endif /* IRON_RUNTIME_H */
