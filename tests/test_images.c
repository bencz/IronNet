/*
 * IronNet CLR Interpreter
 * test_images.c - Malformed image tests
 *
 * Takes the corlib, an assembly that has methods with exception clauses and nested types, and a generic-heavy assembly.
 * Loads the first assembly, then copies with header fields, method headers and exception sections corrupted, and copies
 * with every byte changed in turn, through the PE loader, the metadata reader and the method body parser. Copies with
 * cyclic type metadata, and copies of the generic assembly with each metadata-table byte changed, go through the type
 * loader. A corrupted image must be rejected with an error or read within its bounds; the sanitizer
 * builds turn any out-of-bounds access into a failure.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iron/iron.h"

typedef struct image_summary {
    iron_bool pe_loaded;
    iron_bool metadata_loaded;
    iron_u32 method_count;
    iron_u32 parsed_methods;
    iron_u32 clause_count;
} image_summary_t;

typedef struct eh_method {
    iron_size offset;
    iron_size header_size;
    iron_size section_offset;
} eh_method_t;

static int g_failures = 0;

#define CHECK(cond, what) do { \
    if (!(cond)) { \
        printf("FAILED: %s (%s, line %d)\n", what, #cond, __LINE__); \
        g_failures++; \
    } \
} while (0)

static iron_u8 *read_file(const char *path, iron_size *size)
{
    FILE *file;
    iron_u8 *data;
    long length;

    file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) <= 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = (iron_u8 *)malloc((size_t)length);
    if (data && fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        data = NULL;
    }
    fclose(file);
    *size = (iron_size)length;
    return data;
}

/* Runs the image through the loader, the metadata reader and the method body parser. */
static image_summary_t load_image(const iron_u8 *data, iron_size size)
{
    image_summary_t summary;
    iron_pe_image_t image;
    iron_metadata_t metadata;
    iron_u32 row;

    memset(&summary, 0, sizeof(summary));
    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL))) {
        return summary;
    }
    summary.pe_loaded = IRON_TRUE;
    if (iron_pe_is_cli(&image) && IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        summary.metadata_loaded = IRON_TRUE;
        summary.method_count = iron_metadata_table_rows(&metadata, IRON_TABLE_METHOD_DEF);
        for (row = 1; row <= summary.method_count; row++) {
            iron_method_def_row_t method;
            iron_method_body_t body;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, row), &method))) {
                continue;
            }
            if (IRON_RESULT_OK(iron_parse_method_body(&image, method.rva, &body, NULL))) {
                summary.parsed_methods++;
                summary.clause_count += body.exception_count;
                iron_free_method_body(&body, NULL);
            }
        }
        iron_metadata_free(&metadata);
    }
    iron_pe_free(&image);
    return summary;
}

static image_summary_t load_patched(const iron_u8 *data, iron_size size, iron_size offset, const iron_u8 *bytes, iron_size count)
{
    image_summary_t summary;
    iron_u8 *copy;

    copy = (iron_u8 *)malloc(size);
    if (!copy) {
        memset(&summary, 0, sizeof(summary));
        return summary;
    }
    memcpy(copy, data, size);
    memcpy(copy + offset, bytes, count);
    summary = load_image(copy, size);
    free(copy);
    return summary;
}

/* Finds the first fat method with an exception section; its section starts at the next 4-byte RVA boundary after the
 * code (II.25.4.5). */
static iron_bool find_eh_method(const iron_u8 *data, iron_size size, eh_method_t *found)
{
    iron_pe_image_t image;
    iron_metadata_t metadata;
    iron_bool result = IRON_FALSE;
    iron_u32 row;

    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL))) {
        return IRON_FALSE;
    }
    if (IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        for (row = 1; !result && row <= iron_metadata_table_rows(&metadata, IRON_TABLE_METHOD_DEF); row++) {
            iron_method_def_row_t method;
            iron_method_body_t body;
            const iron_u8 *start;
            iron_size available;

            if (!IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, row), &method)) ||
                !IRON_RESULT_OK(iron_parse_method_body(&image, method.rva, &body, NULL))) {
                continue;
            }
            if (body.is_fat && body.exception_count > 0 && iron_pe_rva_to_span(&image, method.rva, &start, &available)) {
                iron_u32 code_end_rva = method.rva + (iron_u32)(body.code - start) + body.code_size;

                found->offset = (iron_size)(start - data);
                found->header_size = (iron_size)(body.code - start);
                found->section_offset = found->offset + found->header_size + body.code_size + ((4u - (code_end_rva & 3u)) & 3u);
                result = IRON_TRUE;
            }
            iron_free_method_body(&body, NULL);
        }
        iron_metadata_free(&metadata);
    }
    iron_pe_free(&image);
    return result;
}

static void write_u32(iron_u8 *bytes, iron_u32 value)
{
    iron_write_u32_le(bytes, value);
}

/* Writes value as a little-endian index of width bytes (2 or 4) at offset of a copy of the image. */
static iron_u8 *patched_copy(const iron_u8 *data, iron_size size, iron_size offset, iron_u32 value, iron_u32 width)
{
    iron_u8 *copy;

    copy = (iron_u8 *)malloc(size);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, data, size);
    if (width == 2) {
        iron_write_u16_le(copy + offset, (iron_u16)value);
    } else {
        iron_write_u32_le(copy + offset, value);
    }
    return copy;
}

/* Whether the base and enclosing chains of type end within a few links and pass only through loaded types. */
static iron_bool chains_are_sound(const iron_runtime_type_t *type)
{
    const iron_runtime_type_t *current;
    iron_u32 steps;

    for (steps = 0, current = type->base_type; current; current = current->base_type, steps++) {
        if (steps > 64 || !current->name) {
            return IRON_FALSE;
        }
    }
    for (steps = 0, current = type->declaring_type; current; current = current->declaring_type, steps++) {
        if (steps > 64 || !current->name) {
            return IRON_FALSE;
        }
    }
    return IRON_TRUE;
}

/* Loads the image into a domain beside the corlib and resolves every type it defines, computing their layouts.
 * Returns the number of types that resolved; a cycle must make resolution fail instead of recursing without end, and
 * leave no resolved type linked to one whose load was abandoned. */
static iron_u32 load_types(const char *corlib_path, const iron_u8 *data, iron_size size, iron_bool *loaded)
{
    iron_domain_t *domain;
    iron_domain_config_t config;
    iron_assembly_t *corlib;
    iron_assembly_t *assembly;
    iron_u32 resolved = 0;
    iron_u32 row;

    *loaded = IRON_FALSE;
    memset(&config, 0, sizeof(config));
    config.name = "images";
    config.base_path = ".";
    if (!IRON_RESULT_OK(iron_domain_create(&domain, &config, NULL))) {
        return 0;
    }
    if (IRON_RESULT_OK(iron_domain_load_assembly(domain, corlib_path, &corlib)) &&
        IRON_RESULT_OK(iron_domain_load_assembly_memory(domain, data, size, &assembly))) {
        *loaded = IRON_TRUE;
        for (row = 1; row <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF); row++) {
            iron_runtime_type_t *type;

            type = iron_type_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row));
            if (type && IRON_RESULT_OK(iron_type_compute_layout(type))) {
                resolved++;
            }
        }
        for (row = 1; row <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF); row++) {
            const iron_runtime_type_t *type = assembly->types ? &assembly->types[row - 1] : NULL;

            CHECK(!type || !type->name || chains_are_sound(type), "no loaded type links to a type whose load was abandoned");
        }
        /* Constructed types and member references go through generic instantiation and member lookup by name. */
        for (row = 1; row <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_SPEC); row++) {
            (void)iron_type_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_SPEC, row));
        }
        for (row = 1; row <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_MEMBER_REF); row++) {
            (void)iron_field_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_MEMBER_REF, row));
            (void)iron_method_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_MEMBER_REF, row));
        }
    }
    iron_domain_destroy(domain);
    return resolved;
}

/* Every byte of the metadata tables of a generic-heavy assembly changed in turn, through the type loader. */
static void sweep_type_loading(const char *corlib_path, const iron_u8 *data, iron_size size)
{
    iron_pe_image_t image;
    iron_metadata_t metadata;
    iron_size start;
    iron_size end;
    iron_size offset;
    iron_bool loaded;
    iron_u8 *copy;
    static const iron_u8 masks[] = { 0x04, 0xFF };
    iron_u32 mask;

    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL)) ||
        !IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        CHECK(IRON_FALSE, "load the generic assembly");
        return;
    }
    start = (iron_size)(metadata.streams[IRON_STREAM_TABLES].data - data);
    end = start + metadata.streams[IRON_STREAM_TABLES].size;
    iron_metadata_free(&metadata);
    iron_pe_free(&image);

    copy = (iron_u8 *)malloc(size);
    CHECK(copy != NULL, "allocate the mutated copy");
    if (!copy) {
        return;
    }
    for (offset = start; offset < end; offset++) {
        for (mask = 0; mask < sizeof(masks); mask++) {
            memcpy(copy, data, size);
            copy[offset] ^= masks[mask];
            (void)load_types(corlib_path, copy, size, &loaded);
        }
    }
    free(copy);
}

/* Cyclic metadata (II.9.1 forbids inheritance cycles; a type cannot enclose itself or scope its own reference). */
static void check_cycles(const char *corlib_path, const iron_u8 *data, iron_size size)
{
    iron_pe_image_t image;
    iron_metadata_t metadata;
    const iron_metadata_table_t *table;
    iron_u32 string_size;
    iron_u32 baseline;
    iron_u32 resolved;
    iron_u32 row;
    iron_bool loaded;
    iron_size offset;
    iron_u8 *copy;
    const iron_u8 *strings_name;

    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL)) ||
        !IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        CHECK(IRON_FALSE, "load the image for the cycle checks");
        return;
    }
    baseline = load_types(corlib_path, data, size, &loaded);
    CHECK(loaded && baseline == iron_metadata_table_rows(&metadata, IRON_TABLE_TYPE_DEF), "every type of the unmodified image loads");
    string_size = metadata.string_index_large ? 4u : 2u;

    /* TypeDef: Flags (4 bytes), TypeName, TypeNamespace, Extends (II.22.37); TypeDefOrRef tag 0 is TypeDef (II.24.2.6). */
    table = &metadata.tables[IRON_TABLE_TYPE_DEF];
    for (row = 2; row <= table->row_count; row++) {
        offset = (iron_size)(table->data - data) + (iron_size)(row - 1) * table->row_size + 4 + 2 * string_size;
        copy = patched_copy(data, size, offset, row << 2, metadata.coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF]);
        if (copy) {
            resolved = load_types(corlib_path, copy, size, &loaded);
            CHECK(resolved < baseline, "a type that extends itself does not load");
            free(copy);
        }
    }

    /* Two classes that extend each other. */
    if (table->row_count >= 3) {
        iron_size first = (iron_size)(table->data - data) + (iron_size)1 * table->row_size + 4 + 2 * string_size;
        iron_size second = (iron_size)(table->data - data) + (iron_size)2 * table->row_size + 4 + 2 * string_size;
        iron_u32 width = metadata.coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];

        copy = patched_copy(data, size, first, 3u << 2, width);
        if (copy) {
            if (width == 2) {
                iron_write_u16_le(copy + second, (iron_u16)(2u << 2));
            } else {
                iron_write_u32_le(copy + second, 2u << 2);
            }
            resolved = load_types(corlib_path, copy, size, &loaded);
            CHECK(resolved < baseline, "two types that extend each other do not load");
            free(copy);
        }
    }

    /* TypeRef: ResolutionScope first (II.22.38); ResolutionScope tag 3 is TypeRef. */
    table = &metadata.tables[IRON_TABLE_TYPE_REF];
    for (row = 1; row <= table->row_count; row++) {
        offset = (iron_size)(table->data - data) + (iron_size)(row - 1) * table->row_size;
        copy = patched_copy(data, size, offset, (row << 2) | 3u, metadata.coded_index_sizes[IRON_CODED_RESOLUTION_SCOPE]);
        if (copy) {
            (void)load_types(corlib_path, copy, size, &loaded);
            free(copy);
        }
    }

    /* NestedClass: NestedClass, EnclosingClass (II.22.32); a type enclosing itself. */
    table = &metadata.tables[IRON_TABLE_NESTED_CLASS];
    CHECK(table->row_count > 0, "the image has nested types");
    for (row = 1; row <= table->row_count; row++) {
        iron_u32 index_size = metadata.table_index_sizes[IRON_TABLE_TYPE_DEF];
        iron_u32 nested;

        offset = (iron_size)(table->data - data) + (iron_size)(row - 1) * table->row_size;
        nested = index_size == 2 ? iron_read_u16_le(data + offset) : iron_read_u32_le(data + offset);
        copy = patched_copy(data, size, offset + index_size, nested, index_size);
        if (copy) {
            resolved = load_types(corlib_path, copy, size, &loaded);
            CHECK(resolved < baseline, "a type nested in itself does not load");
            free(copy);
        }
    }

    /* Two nested types that enclose each other. */
    if (table->row_count >= 2) {
        iron_u32 index_size = metadata.table_index_sizes[IRON_TABLE_TYPE_DEF];
        iron_size first = (iron_size)(table->data - data);
        iron_size second = first + table->row_size;
        iron_u32 first_nested = index_size == 2 ? iron_read_u16_le(data + first) : iron_read_u32_le(data + first);
        iron_u32 second_nested = index_size == 2 ? iron_read_u16_le(data + second) : iron_read_u32_le(data + second);

        copy = patched_copy(data, size, first + index_size, second_nested, index_size);
        if (copy) {
            if (index_size == 2) {
                iron_write_u16_le(copy + second + index_size, (iron_u16)first_nested);
            } else {
                iron_write_u32_le(copy + second + index_size, first_nested);
            }
            resolved = load_types(corlib_path, copy, size, &loaded);
            CHECK(resolved < baseline, "two types that enclose each other do not load");
            free(copy);
        }
    }

    /* Without its #Strings heap (II.24.2.3), metadata with type rows is rejected. */
    strings_name = NULL;
    for (offset = (iron_size)(metadata.base - data); offset + 9 <= size; offset++) {
        if (memcmp(data + offset, "#Strings", 9) == 0) {
            strings_name = data + offset;
            break;
        }
    }
    CHECK(strings_name != NULL, "find the #Strings stream header");
    if (strings_name) {
        /* "#StringX": the stream header keeps its length, so only the heap goes missing. */
        copy = patched_copy(data, size, (iron_size)(strings_name - data) + 7, 'X', 2);
        if (copy) {
            (void)load_types(corlib_path, copy, size, &loaded);
            CHECK(!loaded, "metadata without a #Strings heap is rejected");
            free(copy);
        }
    }

    iron_metadata_free(&metadata);
    iron_pe_free(&image);
}

/* The owner of child row by brute force: the last owner whose list starts at or before it. */
static iron_u32 brute_list_owner(const iron_u32 *starts, iron_u32 owner_count, iron_u32 row)
{
    iron_u32 owner = 0;
    iron_u32 index;

    for (index = 1; index <= owner_count; index++) {
        if (starts[index - 1] <= row) {
            owner = index;
        }
    }
    return owner;
}

/* Lookup helpers against brute force on the unmodified image, then list columns broken two ways must be rejected. */
static void check_metadata_lookups(const iron_u8 *data, iron_size size)
{
    iron_pe_image_t image;
    iron_metadata_t metadata;
    iron_u32 type_count;
    iron_u32 method_count;
    iron_u32 nested_count;
    iron_u32 *field_starts;
    iron_u32 *method_starts;
    iron_u32 *param_starts;
    iron_u32 row;
    iron_u32 mismatches;
    iron_u32 string_size;
    iron_size column;
    iron_u32 width;
    iron_u8 *copy;

    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL)) ||
        !IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        CHECK(IRON_FALSE, "load the image for the lookup checks");
        return;
    }
    type_count = iron_metadata_table_rows(&metadata, IRON_TABLE_TYPE_DEF);
    method_count = iron_metadata_table_rows(&metadata, IRON_TABLE_METHOD_DEF);
    field_starts = (iron_u32 *)calloc(type_count + 1, sizeof(iron_u32));
    method_starts = (iron_u32 *)calloc(type_count + 1, sizeof(iron_u32));
    param_starts = (iron_u32 *)calloc(method_count + 1, sizeof(iron_u32));
    CHECK(field_starts && method_starts && param_starts, "allocate the list starts");
    if (!field_starts || !method_starts || !param_starts) {
        free(field_starts);
        free(method_starts);
        free(param_starts);
        iron_metadata_free(&metadata);
        iron_pe_free(&image);
        return;
    }
    for (row = 1; row <= type_count; row++) {
        iron_type_def_row_t type_row;
        iron_u32 coded;

        CHECK(IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row), &type_row)), "read a TypeDef row");
        field_starts[row - 1] = type_row.field_list;
        method_starts[row - 1] = type_row.method_list;
        CHECK(iron_metadata_encode_coded(&metadata, IRON_CODED_TYPE_DEF_OR_REF, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row), &coded) &&
              iron_metadata_decode_coded(&metadata, IRON_CODED_TYPE_DEF_OR_REF, coded) == IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row),
              "a TypeDef token survives a TypeDefOrRef encode and decode");
    }
    for (row = 1; row <= method_count; row++) {
        iron_method_def_row_t method_row;

        CHECK(IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, row), &method_row)), "read a MethodDef row");
        param_starts[row - 1] = method_row.param_list;
    }

    mismatches = 0;
    for (row = 1; row <= iron_metadata_table_rows(&metadata, IRON_TABLE_FIELD); row++) {
        mismatches += iron_metadata_list_owner(&metadata, IRON_METADATA_LIST_TYPE_FIELDS, row) != brute_list_owner(field_starts, type_count, row);
    }
    for (row = 1; row <= method_count; row++) {
        mismatches += iron_metadata_list_owner(&metadata, IRON_METADATA_LIST_TYPE_METHODS, row) != brute_list_owner(method_starts, type_count, row);
    }
    for (row = 1; row <= iron_metadata_table_rows(&metadata, IRON_TABLE_PARAM); row++) {
        mismatches += iron_metadata_list_owner(&metadata, IRON_METADATA_LIST_METHOD_PARAMS, row) != brute_list_owner(param_starts, method_count, row);
    }
    CHECK(mismatches == 0, "iron_metadata_list_owner matches a scan for every field, method and parameter");

    /* NestedClass is sorted by NestedClass (II.22.32): the key range holds exactly the rows with that key. */
    nested_count = iron_metadata_table_rows(&metadata, IRON_TABLE_NESTED_CLASS);
    CHECK(nested_count > 0, "the image has nested types");
    mismatches = 0;
    for (row = 1; row <= type_count; row++) {
        iron_u32 first;
        iron_u32 last;
        iron_u32 nested_row;
        iron_u32 expected = 0;
        iron_u32 found = 0;

        iron_metadata_key_rows(&metadata, IRON_TABLE_NESTED_CLASS, row, &first, &last);
        for (nested_row = 1; nested_row <= nested_count; nested_row++) {
            iron_nested_class_row_t nested;

            if (IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, nested_row), &nested)) && nested.nested_class == row) {
                expected++;
                found += nested_row >= first && nested_row < last;
            }
        }
        mismatches += found != expected;
    }
    CHECK(mismatches == 0, "iron_metadata_key_rows covers every NestedClass row of each type");

    /* TypeDef: Flags (4 bytes), TypeName, TypeNamespace, Extends, FieldList (II.22.37). */
    string_size = metadata.string_index_large ? 4u : 2u;
    width = metadata.table_index_sizes[IRON_TABLE_FIELD];
    row = 2;
    while (row <= type_count && field_starts[row - 2] < 2) {
        row++;
    }
    CHECK(row <= type_count, "a type whose field list starts past the first field");
    if (row <= type_count) {
        column = (iron_size)(metadata.tables[IRON_TABLE_TYPE_DEF].data - data) + (iron_size)(row - 1) * metadata.tables[IRON_TABLE_TYPE_DEF].row_size +
                 4 + 2 * string_size + metadata.coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
        copy = patched_copy(data, size, column, field_starts[row - 2] - 1, width);
        if (copy) {
            CHECK(!load_image(copy, size).metadata_loaded, "a FieldList column that decreases is rejected");
            free(copy);
        }
        copy = patched_copy(data, size, column, iron_metadata_table_rows(&metadata, IRON_TABLE_FIELD) + 2, width);
        if (copy) {
            CHECK(!load_image(copy, size).metadata_loaded, "a FieldList column past the Field table is rejected");
            free(copy);
        }
    }

    free(field_starts);
    free(method_starts);
    free(param_starts);
    iron_metadata_free(&metadata);
    iron_pe_free(&image);
}

/* Runs the parameterless entry point of an image; IRON_FALSE when the image does not load, or Main throws or fails.
 * iron_exec_method returns an unhandled exception to the caller (iron_exec_entry_point would end the process). */
static iron_bool run_image(const char *corlib_path, const iron_u8 *data, iron_size size)
{
    iron_domain_t *domain = NULL;
    iron_exec_context_t *ctx = NULL;
    iron_exec_config_t exec_config = IRON_EXEC_DEFAULT_CONFIG;
    iron_domain_config_t config;
    iron_assembly_t *corlib;
    iron_assembly_t *assembly;
    iron_runtime_method_t *entry_point;
    iron_stack_value_t result;
    iron_bool ran = IRON_FALSE;

    memset(&config, 0, sizeof(config));
    config.name = "images";
    config.base_path = ".";
    if (IRON_RESULT_OK(iron_domain_create(&domain, &config, NULL)) &&
        IRON_RESULT_OK(iron_exec_create(&ctx, domain, &exec_config)) &&
        IRON_RESULT_OK(iron_register_corlib(ctx)) &&
        IRON_RESULT_OK(iron_domain_load_assembly(domain, corlib_path, &corlib)) &&
        IRON_RESULT_OK(iron_domain_load_assembly_memory(domain, data, size, &assembly)) &&
        (entry_point = iron_assembly_get_entry_point(assembly)) != NULL) {
        memset(&result, 0, sizeof(result));
        ran = IRON_RESULT_OK(iron_exec_method(ctx, entry_point, NULL, 0, &result)) && result.value.i32 == 0;
    }
    if (ctx) {
        iron_exec_destroy(ctx);
    }
    if (domain) {
        iron_domain_destroy(domain);
    }
    return ran;
}

/* A FieldList that still never decreases but gives a type a field of its neighbour: field accesses through objects,
 * byrefs and pointers must stay inside the storage they reach (run under AddressSanitizer by the asan preset). */
static void run_with_shifted_field_lists(const char *corlib_path, const iron_u8 *data, iron_size size)
{
    iron_pe_image_t image;
    iron_metadata_t metadata;
    const iron_metadata_table_t *table;
    iron_u32 string_size;
    iron_u32 width;
    iron_u32 row;
    iron_u32 previous;
    iron_u32 shifted = 0;

    if (!IRON_RESULT_OK(iron_pe_load(&image, data, size, IRON_FALSE, NULL)) ||
        !IRON_RESULT_OK(iron_metadata_init(&metadata, &image, NULL))) {
        CHECK(IRON_FALSE, "load the value type image");
        return;
    }
    CHECK(run_image(corlib_path, data, size), "the unmodified value type image runs");
    string_size = metadata.string_index_large ? 4u : 2u;
    width = metadata.table_index_sizes[IRON_TABLE_FIELD];
    table = &metadata.tables[IRON_TABLE_TYPE_DEF];
    previous = 0;
    for (row = 1; row <= table->row_count; row++) {
        iron_type_def_row_t type_row;
        iron_size column;
        iron_u8 *copy;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&metadata, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, row), &type_row))) {
            continue;
        }
        if (row > 1 && type_row.field_list > previous) {
            /* TypeDef: Flags (4 bytes), TypeName, TypeNamespace, Extends, FieldList (II.22.37). */
            column = (iron_size)(table->data - data) + (iron_size)(row - 1) * table->row_size + 4 + 2 * string_size +
                     metadata.coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
            copy = patched_copy(data, size, column, type_row.field_list - 1, width);
            if (copy) {
                (void)run_image(corlib_path, copy, size);
                free(copy);
                shifted++;
            }
        }
        previous = type_row.field_list;
    }
    CHECK(shifted > 0, "some field list could be shifted");
    iron_metadata_free(&metadata);
    iron_pe_free(&image);
}

int main(int argc, char **argv)
{
    iron_u8 *data;
    iron_u8 *shifted;
    iron_size size;
    iron_size offset;
    iron_u32 lfanew;
    iron_u32 section_table;
    iron_u16 section_count;
    iron_u16 i;
    iron_u16 unmapped_sections;
    image_summary_t baseline;
    image_summary_t summary;
    eh_method_t eh_method;
    iron_u8 bytes[4];

    if (argc != 5) {
        fprintf(stderr, "usage: %s <corlib> <assembly with exception clauses and nested types> <generic assembly> <value type assembly>\n", argv[0]);
        return 2;
    }
    if (!IRON_RESULT_OK(iron_init())) {
        fprintf(stderr, "cannot initialize the runtime\n");
        return 2;
    }
    data = read_file(argv[2], &size);
    if (!data) {
        fprintf(stderr, "cannot read %s\n", argv[2]);
        return 2;
    }

    baseline = load_image(data, size);
    CHECK(baseline.metadata_loaded, "the unmodified image loads");
    CHECK(baseline.parsed_methods == baseline.method_count, "every method body of the unmodified image parses");
    CHECK(baseline.clause_count > 0, "the image has exception clauses");

    /* A buffer that is not 4-byte aligned must decode the same exception clauses. */
    shifted = (iron_u8 *)malloc(size + 1);
    CHECK(shifted != NULL, "allocate the shifted copy");
    if (shifted) {
        memcpy(shifted + 1, data, size);
        summary = load_image(shifted + 1, size);
        CHECK(summary.clause_count == baseline.clause_count, "an unaligned buffer decodes the same exception clauses");
        free(shifted);
    }

    lfanew = iron_read_u32_le(data + 0x3C);
    section_count = iron_read_u16_le(data + lfanew + IRON_PE_SIGNATURE_SIZE + 2);
    section_table = lfanew + IRON_PE_SIGNATURE_SIZE + IRON_COFF_HEADER_SIZE +
                    iron_read_u16_le(data + lfanew + IRON_PE_SIGNATURE_SIZE + 16);

    write_u32(bytes, 0xFFFFFFF0u);
    summary = load_patched(data, size, 0x3C, bytes, 4);
    CHECK(!summary.pe_loaded, "e_lfanew past the end of the file is rejected");

    unmapped_sections = 0;
    for (i = 0; i < section_count; i++) {
        summary = load_patched(data, size, section_table + (iron_size)i * IRON_SECTION_HEADER_SIZE + 20, bytes, 4);
        if (!summary.metadata_loaded) {
            unmapped_sections++;
        }
    }
    CHECK(unmapped_sections > 0, "moving the raw data of the CLI section past the end of the file unmaps it");

    CHECK(find_eh_method(data, size, &eh_method), "find a fat method with an exception section");
    if (!g_failures) {
        write_u32(bytes, 0x7FFFFFF0u);
        summary = load_patched(data, size, eh_method.offset + 4, bytes, 4);
        CHECK(summary.parsed_methods == baseline.parsed_methods - 1, "a code size past the section is rejected");

        bytes[0] = (iron_u8)(data[eh_method.offset + 1] & 0x0F);
        summary = load_patched(data, size, eh_method.offset + 1, bytes, 1);
        CHECK(summary.parsed_methods == baseline.parsed_methods - 1, "a fat header size below 12 bytes is rejected");

        bytes[0] = (iron_u8)(data[eh_method.section_offset] | IRON_METHOD_SECT_FAT_FORMAT);
        bytes[1] = 0xFF;
        bytes[2] = 0xFF;
        bytes[3] = 0xFF;
        summary = load_patched(data, size, eh_method.section_offset, bytes, 4);
        CHECK(summary.parsed_methods == baseline.parsed_methods - 1, "an exception section past the section is rejected");

        bytes[0] = 0;
        summary = load_patched(data, size, eh_method.section_offset + 1, bytes, 1);
        CHECK(summary.parsed_methods == baseline.parsed_methods - 1, "an exception section shorter than its header is rejected");

        bytes[0] = (iron_u8)(data[eh_method.section_offset] | IRON_METHOD_SECT_MORE_SECTS);
        summary = load_patched(data, size, eh_method.section_offset, bytes, 1);
        CHECK(summary.clause_count <= baseline.clause_count, "a chained section is read within the method's section");
    }

    check_metadata_lookups(data, size);
    check_cycles(argv[1], data, size);
    {
        iron_size generic_size;
        iron_u8 *generic_data = read_file(argv[3], &generic_size);

        CHECK(generic_data != NULL, "read the generic assembly");
        if (generic_data) {
            sweep_type_loading(argv[1], generic_data, generic_size);
            free(generic_data);
        }
    }
    {
        iron_size value_type_size;
        iron_u8 *value_type_data = read_file(argv[4], &value_type_size);

        CHECK(value_type_data != NULL, "read the value type assembly");
        if (value_type_data) {
            run_with_shifted_field_lists(argv[1], value_type_data, value_type_size);
            free(value_type_data);
        }
    }

    /* Every byte set to each of two values in turn: no image may make the readers leave its bounds. */
    for (offset = 0; offset < size; offset++) {
        bytes[0] = 0xFF;
        (void)load_patched(data, size, offset, bytes, 1);
        bytes[0] = (iron_u8)(data[offset] ^ 0x80);
        (void)load_patched(data, size, offset, bytes, 1);
    }

    free(data);
    iron_shutdown();
    if (g_failures) {
        printf("%d malformed image check(s) failed\n", g_failures);
        return 1;
    }
    printf("malformed image checks passed\n");
    return 0;
}
