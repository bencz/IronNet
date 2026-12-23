/*
 * IronNet CLR Interpreter
 * binding.c - Assembly binding: AssemblyRef rows to loaded or probed assemblies, and type forwarders (ExportedType)
 */

#include "loader.h"
#include "../core/sha1.h"
#include <string.h>

/* The contract assemblies whose types all live in the corlib: a reference to one binds to the corlib without probing.
 * Other references are probed first, so an application can ship its own library under any name. */
static const char *const corlib_facades[] = { "mscorlib", "netstandard", "System.Runtime", "System.Private.CoreLib" };

/* Forwarders followed before a type is declared missing (a forwarder to a forwarder ...). */
#define IRON_FORWARDER_MAX_HOPS 8u

enum {
    REFERENCE_UNBOUND = 0,
    REFERENCE_BOUND,
    REFERENCE_FAILED
};

/* Assembly names compare without case (as .NET's binder does) in ASCII. */
static iron_bool assembly_names_equal(const char *left, const char *right)
{
    return left && right && iron_ascii_compare_ignore_case(left, right) == 0;
}

/* Cultures compare without case; NULL, "" and "neutral" (the display-name spelling) are the neutral culture. */
static iron_bool cultures_equal(const char *left, const char *right)
{
    iron_bool left_neutral = !left || left[0] == '\0' || assembly_names_equal(left, "neutral");
    iron_bool right_neutral = !right || right[0] == '\0' || assembly_names_equal(right, "neutral");

    return left_neutral || right_neutral ? left_neutral == right_neutral : assembly_names_equal(left, right);
}

void iron_public_key_token(const iron_u8 *public_key, iron_size size, iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE])
{
    iron_u8 digest[IRON_SHA1_DIGEST_SIZE];
    iron_u32 index;

    /* II.6.2.1.3: the token is the last 8 bytes of the SHA-1 hash of the public key, in reverse order. */
    iron_sha1(public_key, size, digest);
    for (index = 0; index < IRON_PUBLIC_KEY_TOKEN_SIZE; index++) {
        token[index] = digest[IRON_SHA1_DIGEST_SIZE - 1 - index];
    }
}

iron_bool iron_assembly_get_public_key_token(const iron_assembly_t *assembly, iron_u8 token[IRON_PUBLIC_KEY_TOKEN_SIZE])
{
    if (!assembly || !assembly->public_key || assembly->public_key_size == 0) {
        return IRON_FALSE;
    }
    iron_public_key_token(assembly->public_key, assembly->public_key_size, token);
    return IRON_TRUE;
}

/* CoreCLR's binder (src/coreclr/binder, TestCandidateRefMatchesDef and IsCompatibleAssemblyVersion): the same name and
 * culture, and a version at least the one asked for. The public key token is not compared (AssemblyName::Equals with
 * INCLUDE_DEFAULT). */
iron_bool iron_assembly_matches_name(const iron_assembly_t *assembly, const iron_assembly_name_t *wanted)
{
    iron_u16 found_version[sizeof(wanted->version) / sizeof(wanted->version[0])];
    iron_u32 index;

    if (!assembly || !wanted || !assembly_names_equal(assembly->name, wanted->name) || !cultures_equal(assembly->culture, wanted->culture)) {
        return IRON_FALSE;
    }
    if (wanted->has_version) {
        found_version[0] = assembly->major_version;
        found_version[1] = assembly->minor_version;
        found_version[2] = assembly->build_number;
        found_version[3] = assembly->revision_number;
        for (index = 0; index < sizeof(found_version) / sizeof(found_version[0]); index++) {
            if (found_version[index] != wanted->version[index]) {
                if (found_version[index] < wanted->version[index]) {
                    return IRON_FALSE;
                }
                break;
            }
        }
    }
    return IRON_TRUE;
}

/* Loads directory/name.dll when the file exists and holds an assembly (the caller checks its identity). */
static iron_assembly_t *probe_directory(iron_domain_t *domain, const char *directory, iron_size directory_length, const char *name)
{
    iron_string_builder_t path;
    iron_assembly_t *loaded = NULL;

    iron_sb_init(&path, domain->allocator, 128);
    if (directory_length != 0) {
        iron_sb_append(&path, directory, directory_length);
        iron_sb_append_char(&path, '/');
    }
    iron_sb_append_cstr(&path, name);
    iron_sb_append_cstr(&path, ".dll");
    if (!iron_sb_failed(&path) && !IRON_RESULT_OK(iron_domain_load_assembly(domain, path.data, &loaded))) {
        loaded = NULL;
    }
    iron_sb_destroy(&path);
    return loaded;
}

/* The length of the directory part of path, 0 when it has none. */
static iron_size directory_length(const char *path)
{
    const char *slash;
    const char *backslash;

    if (!path) {
        return 0;
    }
    slash = strrchr(path, '/');
    backslash = strrchr(path, '\\');
    if (backslash && (!slash || backslash > slash)) {
        slash = backslash;
    }
    return slash ? (iron_size)(slash - path) : 0;
}

/* A display or reference name that is one of the corlib's facades. */
static iron_bool is_corlib_facade(const char *name)
{
    iron_u32 index;

    for (index = 0; index < sizeof(corlib_facades) / sizeof(corlib_facades[0]); index++) {
        if (assembly_names_equal(corlib_facades[index], name)) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Binds wanted: an assembly of the domain with that name, the corlib for its facades, then the files name.dll in the
 * directory of requesting (when given), the application directory and the search paths, then the domain's load
 * callback. The assembly found must match wanted (iron_assembly_matches_name); the corlib matches by name. */
iron_assembly_t *iron_domain_bind_assembly(iron_domain_t *domain, const iron_assembly_name_t *wanted, const iron_assembly_t *requesting)
{
    const char *name;
    iron_assembly_t *found;
    iron_u32 index;

    if (!domain || !wanted || !wanted->name || wanted->name[0] == '\0') {
        return NULL;
    }
    name = wanted->name;
    for (index = 0; index < domain->assembly_count; index++) {
        if (assembly_names_equal(domain->assemblies[index]->name, name)) {
            found = domain->assemblies[index];
            return found == domain->corlib || iron_assembly_matches_name(found, wanted) ? found : NULL;
        }
    }
    if (is_corlib_facade(name)) {
        return domain->corlib;
    }

    /* An assembly loaded from memory has no directory to probe. */
    found = requesting && requesting->location ? probe_directory(domain, requesting->location, directory_length(requesting->location), name) : NULL;
    if (!found && domain->base_path) {
        found = probe_directory(domain, domain->base_path, strlen(domain->base_path), name);
    }
    for (index = 0; !found && index < domain->assembly_path_count; index++) {
        found = probe_directory(domain, domain->assembly_paths[index], strlen(domain->assembly_paths[index]), name);
    }
    if (!found && domain->load_callback) {
        found = domain->load_callback(domain, name, domain->load_callback_data);
    }
    return found && iron_assembly_matches_name(found, wanted) ? found : NULL;
}

/* The identity an AssemblyRef row asks for (II.22.5) as the binder compares it: name, culture and version. */
static iron_bool read_reference_name(iron_assembly_t *assembly, const iron_assembly_ref_row_t *reference, iron_assembly_name_t *wanted)
{
    memset(wanted, 0, sizeof(*wanted));
    wanted->name = iron_metadata_get_string(&assembly->metadata, reference->name);
    wanted->culture = reference->culture != 0 ? iron_metadata_get_string(&assembly->metadata, reference->culture) : NULL;
    wanted->version[0] = reference->major_version;
    wanted->version[1] = reference->minor_version;
    wanted->version[2] = reference->build_number;
    wanted->version[3] = reference->revision_number;
    wanted->has_version = IRON_TRUE;
    return wanted->name != NULL;
}

/* Binds an AssemblyRef of assembly. A reference that names no assembly IronNet finds binds to the corlib, which defines
 * the types of the framework contracts; one that finds an assembly of that name with another identity does not bind. */
static iron_assembly_t *bind(iron_assembly_t *assembly, const iron_assembly_ref_row_t *reference)
{
    iron_assembly_name_t wanted;
    iron_assembly_t *found;
    iron_u32 index;

    if (!read_reference_name(assembly, reference, &wanted) || wanted.name[0] == '\0') {
        return NULL;
    }
    found = iron_domain_bind_assembly(assembly->domain, &wanted, assembly);
    if (found) {
        return found;
    }
    for (index = 0; index < assembly->domain->assembly_count; index++) {
        if (assembly_names_equal(assembly->domain->assemblies[index]->name, wanted.name)) {
            return NULL;
        }
    }
    return assembly->domain->corlib;
}

iron_assembly_t *iron_assembly_bind_reference(iron_assembly_t *assembly, iron_token_t token)
{
    iron_u32 row = IRON_TOKEN_INDEX(token);
    iron_u32 count;
    iron_assembly_ref_row_t reference;

    if (!assembly || IRON_TOKEN_TABLE(token) != IRON_TABLE_ASSEMBLY_REF) {
        return NULL;
    }
    count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_ASSEMBLY_REF);
    if (row == 0 || row > count) {
        return NULL;
    }
    if (!assembly->references) {
        assembly->references = (iron_assembly_t **)iron_alloc(assembly->allocator, (iron_size)count * (sizeof(iron_assembly_t *) + 1));
        if (!assembly->references) {
            return NULL;
        }
        memset(assembly->references, 0, (iron_size)count * (sizeof(iron_assembly_t *) + 1));
        assembly->reference_states = (iron_u8 *)(assembly->references + count);
        assembly->reference_count = count;
    }
    if (assembly->reference_states[row - 1] == REFERENCE_UNBOUND) {
        /* Marked failed while it binds: loading the referenced assembly cannot come back to this row and recurse. */
        assembly->reference_states[row - 1] = REFERENCE_FAILED;
        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, token, &reference))) {
            assembly->references[row - 1] = bind(assembly, &reference);
        }
        if (assembly->references[row - 1]) {
            assembly->reference_states[row - 1] = REFERENCE_BOUND;
        }
    }
    return assembly->references[row - 1];
}

iron_runtime_type_t *iron_assembly_resolve_type(iron_assembly_t *assembly, const char *namespace_, const char *name, iron_u32 hops)
{
    iron_runtime_type_t *type;
    iron_u32 row_count;
    iron_u32 row;

    if (!assembly || !name || hops > IRON_FORWARDER_MAX_HOPS) {
        return NULL;
    }
    type = iron_assembly_find_type_counted(assembly, namespace_, namespace_ ? strlen(namespace_) : 0, name);
    if (type) {
        return type;
    }

    /* II.22.14: an ExportedType row whose Implementation is an AssemblyRef forwards the type to that assembly. */
    row_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_EXPORTED_TYPE);
    for (row = 1; row <= row_count; row++) {
        iron_exported_type_row_t exported;
        const char *exported_name;
        const char *exported_namespace;
        iron_token_t implementation;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EXPORTED_TYPE, row), &exported))) {
            continue;
        }
        exported_name = iron_metadata_get_string(&assembly->metadata, exported.name);
        exported_namespace = iron_metadata_get_string(&assembly->metadata, exported.namespace_);
        if (!exported_name || strcmp(exported_name, name) != 0 || strcmp(exported_namespace ? exported_namespace : "", namespace_ ? namespace_ : "") != 0) {
            continue;
        }
        implementation = iron_metadata_decode_coded(&assembly->metadata, IRON_CODED_IMPLEMENTATION, exported.implementation);
        if (IRON_TOKEN_TABLE(implementation) == IRON_TABLE_ASSEMBLY_REF) {
            iron_assembly_t *target = iron_assembly_bind_reference(assembly, implementation);

            return target && target != assembly ? iron_assembly_resolve_type(target, namespace_, name, hops + 1) : NULL;
        }
        return NULL;
    }
    return NULL;
}
