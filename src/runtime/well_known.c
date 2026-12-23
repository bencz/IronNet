/*
 * IronNet CLR Interpreter
 * well_known.c - The corlib types the VM knows by identity, recognized once when they load
 */

#include "loader.h"
#include <string.h>

typedef struct iron_well_known_entry {
    const char *namespace_;
    const char *name;
    iron_well_known_type_t enclosing;  /* IRON_WELL_KNOWN_NONE for a top-level type */
    iron_element_type_t element_type;  /* the primitive's element type (II.23.1.16), IRON_TYPE_END for other types */
    iron_u8 size;                      /* the primitive's storage size; 0 with IRON_TYPE_I or IRON_TYPE_U: a pointer */
} iron_well_known_entry_t;

/* Indexed by iron_well_known_type_t. */
static const iron_well_known_entry_t well_known_entries[IRON_WELL_KNOWN_COUNT] = {
    [IRON_WELL_KNOWN_NONE] = { NULL, NULL, IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_OBJECT] = { "System", "Object", IRON_WELL_KNOWN_NONE, IRON_TYPE_OBJECT, 0 },
    [IRON_WELL_KNOWN_VALUE_TYPE] = { "System", "ValueType", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ENUM] = { "System", "Enum", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_STRING] = { "System", "String", IRON_WELL_KNOWN_NONE, IRON_TYPE_STRING, 0 },
    [IRON_WELL_KNOWN_ARRAY] = { "System", "Array", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_DELEGATE] = { "System", "Delegate", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_MULTICAST_DELEGATE] = { "System", "MulticastDelegate", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_EXCEPTION] = { "System", "Exception", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_TYPE] = { "System", "Type", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_VOID] = { "System", "Void", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_BOOLEAN] = { "System", "Boolean", IRON_WELL_KNOWN_NONE, IRON_TYPE_BOOLEAN, 1 },
    [IRON_WELL_KNOWN_CHAR] = { "System", "Char", IRON_WELL_KNOWN_NONE, IRON_TYPE_CHAR, 2 },
    [IRON_WELL_KNOWN_SBYTE] = { "System", "SByte", IRON_WELL_KNOWN_NONE, IRON_TYPE_I1, 1 },
    [IRON_WELL_KNOWN_BYTE] = { "System", "Byte", IRON_WELL_KNOWN_NONE, IRON_TYPE_U1, 1 },
    [IRON_WELL_KNOWN_INT16] = { "System", "Int16", IRON_WELL_KNOWN_NONE, IRON_TYPE_I2, 2 },
    [IRON_WELL_KNOWN_UINT16] = { "System", "UInt16", IRON_WELL_KNOWN_NONE, IRON_TYPE_U2, 2 },
    [IRON_WELL_KNOWN_INT32] = { "System", "Int32", IRON_WELL_KNOWN_NONE, IRON_TYPE_I4, 4 },
    [IRON_WELL_KNOWN_UINT32] = { "System", "UInt32", IRON_WELL_KNOWN_NONE, IRON_TYPE_U4, 4 },
    [IRON_WELL_KNOWN_INT64] = { "System", "Int64", IRON_WELL_KNOWN_NONE, IRON_TYPE_I8, 8 },
    [IRON_WELL_KNOWN_UINT64] = { "System", "UInt64", IRON_WELL_KNOWN_NONE, IRON_TYPE_U8, 8 },
    [IRON_WELL_KNOWN_SINGLE] = { "System", "Single", IRON_WELL_KNOWN_NONE, IRON_TYPE_R4, 4 },
    [IRON_WELL_KNOWN_DOUBLE] = { "System", "Double", IRON_WELL_KNOWN_NONE, IRON_TYPE_R8, 8 },
    [IRON_WELL_KNOWN_INTPTR] = { "System", "IntPtr", IRON_WELL_KNOWN_NONE, IRON_TYPE_I, 0 },
    [IRON_WELL_KNOWN_UINTPTR] = { "System", "UIntPtr", IRON_WELL_KNOWN_NONE, IRON_TYPE_U, 0 },
    [IRON_WELL_KNOWN_TYPED_REFERENCE] = { "System", "TypedReference", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_NULLABLE] = { "System", "Nullable`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_IENUMERABLE_T] = { "System.Collections.Generic", "IEnumerable`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ICOLLECTION_T] = { "System.Collections.Generic", "ICollection`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ILIST_T] = { "System.Collections.Generic", "IList`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_IREADONLY_COLLECTION_T] = { "System.Collections.Generic", "IReadOnlyCollection`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_IREADONLY_LIST_T] = { "System.Collections.Generic", "IReadOnlyList`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_IENUMERATOR_T] = { "System.Collections.Generic", "IEnumerator`1", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARRAY_ENUMERATOR] = { "System", "ArrayEnumerator", IRON_WELL_KNOWN_ARRAY, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_TYPE_INITIALIZATION_EXCEPTION] = { "System", "TypeInitializationException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_FLAGS_ATTRIBUTE] = { "System", "FlagsAttribute", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_THREAD_STATIC_ATTRIBUTE] = { "System", "ThreadStaticAttribute", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_THREAD] = { "System.Threading", "Thread", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_ASSEMBLY] = { "System.Reflection", "RuntimeAssembly", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_METHOD_INFO] = { "System.Reflection", "RuntimeMethodInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_CONSTRUCTOR_INFO] = { "System.Reflection", "RuntimeConstructorInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_FIELD_INFO] = { "System.Reflection", "RuntimeFieldInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_PROPERTY_INFO] = { "System.Reflection", "RuntimePropertyInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_EVENT_INFO] = { "System.Reflection", "RuntimeEventInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RUNTIME_PARAMETER_INFO] = { "System.Reflection", "RuntimeParameterInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_METHOD_INFO] = { "System.Reflection", "MethodInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_CONSTRUCTOR_INFO] = { "System.Reflection", "ConstructorInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_FIELD_INFO] = { "System.Reflection", "FieldInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_PROPERTY_INFO] = { "System.Reflection", "PropertyInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_EVENT_INFO] = { "System.Reflection", "EventInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_PARAMETER_INFO] = { "System.Reflection", "ParameterInfo", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARGUMENT_OUT_OF_RANGE_EXCEPTION] = { "System", "ArgumentOutOfRangeException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARGUMENT_NULL_EXCEPTION] = { "System", "ArgumentNullException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_NULL_REFERENCE_EXCEPTION] = { "System", "NullReferenceException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_INDEX_OUT_OF_RANGE_EXCEPTION] = { "System", "IndexOutOfRangeException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_INVALID_CAST_EXCEPTION] = { "System", "InvalidCastException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_OVERFLOW_EXCEPTION] = { "System", "OverflowException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_DIVIDE_BY_ZERO_EXCEPTION] = { "System", "DivideByZeroException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARITHMETIC_EXCEPTION] = { "System", "ArithmeticException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_OUT_OF_MEMORY_EXCEPTION] = { "System", "OutOfMemoryException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARRAY_TYPE_MISMATCH_EXCEPTION] = { "System", "ArrayTypeMismatchException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_INVALID_PROGRAM_EXCEPTION] = { "System", "InvalidProgramException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_MISSING_METHOD_EXCEPTION] = { "System", "MissingMethodException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_MISSING_FIELD_EXCEPTION] = { "System", "MissingFieldException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_TYPE_LOAD_EXCEPTION] = { "System", "TypeLoadException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_RANK_EXCEPTION] = { "System", "RankException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_ARGUMENT_EXCEPTION] = { "System", "ArgumentException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
    [IRON_WELL_KNOWN_PLATFORM_NOT_SUPPORTED_EXCEPTION] = { "System", "PlatformNotSupportedException", IRON_WELL_KNOWN_NONE, IRON_TYPE_END, 0 },
};

/* The well-known type of each element type that names a corlib type in a signature (II.23.1.16). */
static const iron_u8 element_type_well_known[IRON_TYPE_OBJECT + 1] = {
    [IRON_TYPE_VOID] = IRON_WELL_KNOWN_VOID,
    [IRON_TYPE_BOOLEAN] = IRON_WELL_KNOWN_BOOLEAN,
    [IRON_TYPE_CHAR] = IRON_WELL_KNOWN_CHAR,
    [IRON_TYPE_I1] = IRON_WELL_KNOWN_SBYTE,
    [IRON_TYPE_U1] = IRON_WELL_KNOWN_BYTE,
    [IRON_TYPE_I2] = IRON_WELL_KNOWN_INT16,
    [IRON_TYPE_U2] = IRON_WELL_KNOWN_UINT16,
    [IRON_TYPE_I4] = IRON_WELL_KNOWN_INT32,
    [IRON_TYPE_U4] = IRON_WELL_KNOWN_UINT32,
    [IRON_TYPE_I8] = IRON_WELL_KNOWN_INT64,
    [IRON_TYPE_U8] = IRON_WELL_KNOWN_UINT64,
    [IRON_TYPE_R4] = IRON_WELL_KNOWN_SINGLE,
    [IRON_TYPE_R8] = IRON_WELL_KNOWN_DOUBLE,
    [IRON_TYPE_STRING] = IRON_WELL_KNOWN_STRING,
    [IRON_TYPE_TYPEDBYREF] = IRON_WELL_KNOWN_TYPED_REFERENCE,
    [IRON_TYPE_I] = IRON_WELL_KNOWN_INTPTR,
    [IRON_TYPE_U] = IRON_WELL_KNOWN_UINTPTR,
    [IRON_TYPE_OBJECT] = IRON_WELL_KNOWN_OBJECT,
};

static iron_bool names_equal(const char *left, const char *right)
{
    return strcmp(left ? left : "", right ? right : "") == 0;
}

iron_bool iron_well_known_type_has_name(iron_well_known_type_t id, const char *namespace_, const char *name)
{
    return id > IRON_WELL_KNOWN_NONE && id < IRON_WELL_KNOWN_COUNT && well_known_entries[id].enclosing == IRON_WELL_KNOWN_NONE &&
           names_equal(name, well_known_entries[id].name) && names_equal(namespace_, well_known_entries[id].namespace_);
}

void iron_well_known_type_recognize(iron_runtime_type_t *type)
{
    iron_domain_t *domain;
    iron_u32 id;

    domain = type->module && type->module->assembly ? type->module->assembly->domain : NULL;
    if (!domain || type->module->assembly != domain->corlib || !type->name) {
        return;
    }

    for (id = IRON_WELL_KNOWN_NONE + 1; id < IRON_WELL_KNOWN_COUNT; id++) {
        const iron_well_known_entry_t *entry = &well_known_entries[id];

        if (domain->well_known_types[id] || !names_equal(type->name, entry->name) || !names_equal(type->namespace_, entry->namespace_)) {
            continue;
        }
        if (entry->enclosing == IRON_WELL_KNOWN_NONE ? type->declaring_type != NULL :
            !type->declaring_type || type->declaring_type->well_known != entry->enclosing) {
            continue;
        }

        type->well_known = (iron_u8)id;
        domain->well_known_types[id] = type;
        return;
    }
}

void iron_well_known_type_configure(iron_runtime_type_t *type)
{
    const iron_well_known_entry_t *entry;

    if (type->well_known == IRON_WELL_KNOWN_NONE) {
        return;
    }
    entry = &well_known_entries[type->well_known];
    if (entry->element_type != IRON_TYPE_END) {
        type->element_type = entry->element_type;
    }
    if (entry->size != 0 || entry->element_type == IRON_TYPE_I || entry->element_type == IRON_TYPE_U) {
        type->kind = IRON_KIND_VALUETYPE;
        type->instance_size = entry->size != 0 ? entry->size : (iron_u32)sizeof(void *);
        type->alignment = type->instance_size;
        type->layout_computed = IRON_TRUE;
    }
}

/* A well-known type loads with the corlib type that defines it; a nested one with its enclosing type. */
iron_runtime_type_t *iron_domain_well_known_type(iron_domain_t *domain, iron_well_known_type_t id)
{
    const iron_well_known_entry_t *entry;

    if (!domain || id <= IRON_WELL_KNOWN_NONE || id >= IRON_WELL_KNOWN_COUNT) {
        return NULL;
    }
    if (domain->well_known_types[id] || !domain->corlib) {
        return domain->well_known_types[id];
    }

    entry = &well_known_entries[id];
    if (entry->enclosing == IRON_WELL_KNOWN_NONE) {
        (void)iron_assembly_find_type(domain->corlib, entry->namespace_, entry->name);
    } else {
        (void)iron_domain_well_known_type(domain, entry->enclosing);
    }
    return domain->well_known_types[id];
}

iron_runtime_type_t *iron_domain_primitive_type(iron_domain_t *domain, iron_element_type_t element_type)
{
    if ((iron_u32)element_type >= sizeof(element_type_well_known) / sizeof(element_type_well_known[0]) ||
        element_type_well_known[element_type] == IRON_WELL_KNOWN_NONE) {
        return NULL;
    }
    return iron_domain_well_known_type(domain, (iron_well_known_type_t)element_type_well_known[element_type]);
}

/* The TypeDef or TypeRef that declares the attribute constructor constructor_token (a MethodDef or MemberRef, the
 * CustomAttributeType of II.22.10); 0 when it is neither or its parent is another kind of row. */
static iron_token_t attribute_type_token(iron_assembly_t *assembly, iron_token_t constructor_token)
{
    if (IRON_TOKEN_TABLE(constructor_token) == IRON_TABLE_METHOD_DEF) {
        iron_u32 owner_row = iron_metadata_list_owner(&assembly->metadata, IRON_METADATA_LIST_TYPE_METHODS, IRON_TOKEN_INDEX(constructor_token));

        return owner_row != 0 ? IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, owner_row) : 0;
    }
    if (IRON_TOKEN_TABLE(constructor_token) == IRON_TABLE_MEMBER_REF) {
        iron_member_ref_row_t member_ref;
        iron_token_t parent;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, constructor_token, &member_ref))) {
            return 0;
        }
        parent = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_MEMBER_REF_PARENT, member_ref.class_);
        return IRON_TOKEN_TABLE(parent) == IRON_TABLE_TYPE_DEF || IRON_TOKEN_TABLE(parent) == IRON_TABLE_TYPE_REF ? parent : 0;
    }
    return 0;
}

iron_bool iron_has_well_known_attribute(iron_module_t *module, iron_token_t parent, iron_well_known_type_t id)
{
    iron_assembly_t *assembly;
    iron_u32 attribute_index;
    iron_u32 attribute_end;
    iron_u32 parent_key;

    if (!module || !module->assembly) {
        return IRON_FALSE;
    }
    assembly = module->assembly;
    if (!iron_metadata_encode_coded(&assembly->metadata, IRON_CODED_HAS_CUSTOM_ATTRIBUTE, parent, &parent_key)) {
        return IRON_FALSE;
    }
    iron_metadata_key_rows(&assembly->metadata, IRON_TABLE_CUSTOM_ATTRIBUTE, parent_key, &attribute_index, &attribute_end);
    for (; attribute_index < attribute_end; attribute_index++) {
        iron_custom_attribute_row_t row;
        iron_token_t type_token;
        const char *namespace_;
        const char *name;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_CUSTOM_ATTRIBUTE, attribute_index), &row)) ||
            iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_HAS_CUSTOM_ATTRIBUTE, row.parent) != parent) {
            continue;
        }
        type_token = attribute_type_token(assembly, iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_CUSTOM_ATTRIBUTE_TYPE, row.type));
        if (type_token != 0 && IRON_RESULT_OK(iron_metadata_get_type_name(&assembly->metadata, type_token, &namespace_, &name)) &&
            iron_well_known_type_has_name(id, namespace_, name) && iron_type_is_well_known(iron_type_resolve_token(module, type_token), id)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}
