/*
 * IronNet CLR Interpreter
 * metadata.c - CLI Metadata reader implementation
 */

#include "iron/metadata.h"
#include <string.h>
#include <stdio.h>

/* ============================================================================
 * Coded Index Tables (ECMA-335 II.24.2.6)
 * ============================================================================ */

/* Tables for each coded index type */
static const iron_table_id_t g_type_def_or_ref_tables[] = {
    IRON_TABLE_TYPE_DEF, IRON_TABLE_TYPE_REF, IRON_TABLE_TYPE_SPEC
};

static const iron_table_id_t g_has_constant_tables[] = {
    IRON_TABLE_FIELD, IRON_TABLE_PARAM, IRON_TABLE_PROPERTY
};

static const iron_table_id_t g_has_custom_attribute_tables[] = {
    IRON_TABLE_METHOD_DEF, IRON_TABLE_FIELD, IRON_TABLE_TYPE_REF,
    IRON_TABLE_TYPE_DEF, IRON_TABLE_PARAM, IRON_TABLE_INTERFACE_IMPL,
    IRON_TABLE_MEMBER_REF, IRON_TABLE_MODULE, /* Permission */ 0xFF,
    IRON_TABLE_PROPERTY, IRON_TABLE_EVENT, IRON_TABLE_STANDALONE_SIG,
    IRON_TABLE_MODULE_REF, IRON_TABLE_TYPE_SPEC, IRON_TABLE_ASSEMBLY,
    IRON_TABLE_ASSEMBLY_REF, IRON_TABLE_FILE, IRON_TABLE_EXPORTED_TYPE,
    IRON_TABLE_MANIFEST_RESOURCE, IRON_TABLE_GENERIC_PARAM,
    IRON_TABLE_GENERIC_PARAM_CONSTRAINT, IRON_TABLE_METHOD_SPEC
};

static const iron_table_id_t g_has_field_marshal_tables[] = {
    IRON_TABLE_FIELD, IRON_TABLE_PARAM
};

static const iron_table_id_t g_has_decl_security_tables[] = {
    IRON_TABLE_TYPE_DEF, IRON_TABLE_METHOD_DEF, IRON_TABLE_ASSEMBLY
};

static const iron_table_id_t g_member_ref_parent_tables[] = {
    IRON_TABLE_TYPE_DEF, IRON_TABLE_TYPE_REF, IRON_TABLE_MODULE_REF,
    IRON_TABLE_METHOD_DEF, IRON_TABLE_TYPE_SPEC
};

static const iron_table_id_t g_has_semantics_tables[] = {
    IRON_TABLE_EVENT, IRON_TABLE_PROPERTY
};

static const iron_table_id_t g_method_def_or_ref_tables[] = {
    IRON_TABLE_METHOD_DEF, IRON_TABLE_MEMBER_REF
};

static const iron_table_id_t g_member_forwarded_tables[] = {
    IRON_TABLE_FIELD, IRON_TABLE_METHOD_DEF
};

static const iron_table_id_t g_implementation_tables[] = {
    IRON_TABLE_FILE, IRON_TABLE_ASSEMBLY_REF, IRON_TABLE_EXPORTED_TYPE
};

static const iron_table_id_t g_custom_attribute_type_tables[] = {
    0xFF, 0xFF, IRON_TABLE_METHOD_DEF, IRON_TABLE_MEMBER_REF, 0xFF
};

static const iron_table_id_t g_resolution_scope_tables[] = {
    IRON_TABLE_MODULE, IRON_TABLE_MODULE_REF, IRON_TABLE_ASSEMBLY_REF,
    IRON_TABLE_TYPE_REF
};

static const iron_table_id_t g_type_or_method_def_tables[] = {
    IRON_TABLE_TYPE_DEF, IRON_TABLE_METHOD_DEF
};

/* Coded index info */
typedef struct {
    const iron_table_id_t *tables;
    iron_u8 table_count;
    iron_u8 tag_bits;
} coded_index_info_t;

static const coded_index_info_t g_coded_index_info[] = {
    { g_type_def_or_ref_tables, 3, 2 },
    { g_has_constant_tables, 3, 2 },
    { g_has_custom_attribute_tables, 22, 5 },
    { g_has_field_marshal_tables, 2, 1 },
    { g_has_decl_security_tables, 3, 2 },
    { g_member_ref_parent_tables, 5, 3 },
    { g_has_semantics_tables, 2, 1 },
    { g_method_def_or_ref_tables, 2, 1 },
    { g_member_forwarded_tables, 2, 1 },
    { g_implementation_tables, 3, 2 },
    { g_custom_attribute_type_tables, 5, 3 },
    { g_resolution_scope_tables, 4, 2 },
    { g_type_or_method_def_tables, 2, 1 }
};

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static void verify_sorted_tables(iron_metadata_t *meta);
static iron_result_t verify_lists(const iron_metadata_t *meta);

static iron_u8 compute_coded_index_size(const iron_metadata_t *meta,
                                         iron_coded_index_t type)
{
    const coded_index_info_t *info = &g_coded_index_info[type];
    iron_u32 max_rows = 0;
    iron_u8 i;
    
    for (i = 0; i < info->table_count; i++) {
        iron_table_id_t table = info->tables[i];
        if (table != 0xFF && meta->tables[table].row_count > max_rows) {
            max_rows = meta->tables[table].row_count;
        }
    }
    
    if (max_rows < ((iron_u32)1 << (16 - info->tag_bits))) {
        return 2;
    }
    return 4;
}

static iron_u8 compute_table_index_size(const iron_metadata_t *meta,
                                         iron_table_id_t table)
{
    if (meta->tables[table].row_count < 0x10000) {
        return 2;
    }
    return 4;
}

static iron_u32 read_index(const iron_u8 **ptr, iron_u8 size)
{
    iron_u32 value;
    if (size == 2) {
        value = iron_read_u16_le(*ptr);
        *ptr += 2;
    } else {
        value = iron_read_u32_le(*ptr);
        *ptr += 4;
    }
    return value;
}

/* ============================================================================
 * Stream Parsing
 * ============================================================================ */

static iron_result_t parse_streams(iron_metadata_t *meta, const iron_u8 *base,
                                    iron_size size, iron_u16 stream_count)
{
    const iron_u8 *ptr = base;
    const iron_u8 *end = base + size;
    iron_u16 i;
    
    for (i = 0; i < stream_count; i++) {
        iron_u32 offset, stream_size;
        const char *name;
        iron_size name_len;
        iron_stream_type_t type;
        
        const char *name_end;
        iron_size header_name_size;

        if ((iron_size)(end - ptr) < 8) {
            return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Stream header truncated");
        }
        
        offset = iron_read_u32_le(ptr);
        stream_size = iron_read_u32_le(ptr + 4);
        ptr += 8;
        
        name = (const char *)ptr;
        name_end = (const char *)memchr(ptr, '\0', (iron_size)(end - ptr));
        if (!name_end) {
            return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Stream name is not null-terminated");
        }
        name_len = (iron_size)(name_end - name);
        
        /* Align to 4 bytes */
        if (name_len > (iron_size)-1 - 4) {
            return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Stream name length overflow");
        }
        header_name_size = (name_len + 4) & ~(iron_size)3;
        if (header_name_size > (iron_size)(end - ptr)) {
            return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Stream header name is truncated");
        }
        ptr += header_name_size;

        if ((iron_size)offset > meta->size || (iron_size)stream_size > meta->size - (iron_size)offset) {
            return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Stream range exceeds metadata bounds");
        }
        
        /* Identify stream type */
        if (strcmp(name, "#~") == 0 || strcmp(name, "#-") == 0) {
            type = IRON_STREAM_TABLES;
        } else if (strcmp(name, "#Strings") == 0) {
            type = IRON_STREAM_STRINGS;
        } else if (strcmp(name, "#US") == 0) {
            type = IRON_STREAM_US;
        } else if (strcmp(name, "#GUID") == 0) {
            type = IRON_STREAM_GUID;
        } else if (strcmp(name, "#Blob") == 0) {
            type = IRON_STREAM_BLOB;
        } else {
            continue; /* Unknown stream, skip */
        }
        
        meta->streams[type].data = meta->base + offset;
        meta->streams[type].size = stream_size;
    }
    
    return IRON_SUCCESS;
}

/* ============================================================================
 * Tables Parsing
 * ============================================================================ */

/* Row sizes for each table (computed dynamically based on heap sizes) */
static iron_u32 compute_row_size(const iron_metadata_t *meta, iron_table_id_t table)
{
    iron_u32 size = 0;
    iron_u8 str_size = meta->string_index_large ? 4 : 2;
    iron_u8 guid_size = meta->guid_index_large ? 4 : 2;
    iron_u8 blob_size = meta->blob_index_large ? 4 : 2;
    
    switch (table) {
        case IRON_TABLE_MODULE:
            size = 2 + str_size + guid_size * 3;
            break;
        case IRON_TABLE_TYPE_REF:
            size = meta->coded_index_sizes[IRON_CODED_RESOLUTION_SCOPE] +
                   str_size * 2;
            break;
        case IRON_TABLE_TYPE_DEF:
            size = 4 + str_size * 2 +
                   meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF] +
                   meta->table_index_sizes[IRON_TABLE_FIELD] +
                   meta->table_index_sizes[IRON_TABLE_METHOD_DEF];
            break;
        case IRON_TABLE_FIELD_PTR:
            size = meta->table_index_sizes[IRON_TABLE_FIELD];
            break;
        case IRON_TABLE_FIELD:
            size = 2 + str_size + blob_size;
            break;
        case IRON_TABLE_METHOD_PTR:
            size = meta->table_index_sizes[IRON_TABLE_METHOD_DEF];
            break;
        case IRON_TABLE_METHOD_DEF:
            size = 4 + 2 + 2 + str_size + blob_size +
                   meta->table_index_sizes[IRON_TABLE_PARAM];
            break;
        case IRON_TABLE_PARAM_PTR:
            size = meta->table_index_sizes[IRON_TABLE_PARAM];
            break;
        case IRON_TABLE_PARAM:
            size = 2 + 2 + str_size;
            break;
        case IRON_TABLE_INTERFACE_IMPL:
            size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF] +
                   meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
            break;
        case IRON_TABLE_MEMBER_REF:
            size = meta->coded_index_sizes[IRON_CODED_MEMBER_REF_PARENT] +
                   str_size + blob_size;
            break;
        case IRON_TABLE_CONSTANT:
            size = 2 + meta->coded_index_sizes[IRON_CODED_HAS_CONSTANT] + blob_size;
            break;
        case IRON_TABLE_CUSTOM_ATTRIBUTE:
            size = meta->coded_index_sizes[IRON_CODED_HAS_CUSTOM_ATTRIBUTE] +
                   meta->coded_index_sizes[IRON_CODED_CUSTOM_ATTRIBUTE_TYPE] +
                   blob_size;
            break;
        case IRON_TABLE_FIELD_MARSHAL:
            size = meta->coded_index_sizes[IRON_CODED_HAS_FIELD_MARSHAL] + blob_size;
            break;
        case IRON_TABLE_DECL_SECURITY:
            size = 2 + meta->coded_index_sizes[IRON_CODED_HAS_DECL_SECURITY] + blob_size;
            break;
        case IRON_TABLE_CLASS_LAYOUT:
            size = 2 + 4 + meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            break;
        case IRON_TABLE_FIELD_LAYOUT:
            size = 4 + meta->table_index_sizes[IRON_TABLE_FIELD];
            break;
        case IRON_TABLE_STANDALONE_SIG:
            size = blob_size;
            break;
        case IRON_TABLE_EVENT_MAP:
            size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF] +
                   meta->table_index_sizes[IRON_TABLE_EVENT];
            break;
        case IRON_TABLE_EVENT_PTR:
            size = meta->table_index_sizes[IRON_TABLE_EVENT];
            break;
        case IRON_TABLE_EVENT:
            size = 2 + str_size + meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
            break;
        case IRON_TABLE_PROPERTY_MAP:
            size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF] +
                   meta->table_index_sizes[IRON_TABLE_PROPERTY];
            break;
        case IRON_TABLE_PROPERTY_PTR:
            size = meta->table_index_sizes[IRON_TABLE_PROPERTY];
            break;
        case IRON_TABLE_PROPERTY:
            size = 2 + str_size + blob_size;
            break;
        case IRON_TABLE_METHOD_SEMANTICS:
            size = 2 + meta->table_index_sizes[IRON_TABLE_METHOD_DEF] +
                   meta->coded_index_sizes[IRON_CODED_HAS_SEMANTICS];
            break;
        case IRON_TABLE_METHOD_IMPL:
            size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF] +
                   meta->coded_index_sizes[IRON_CODED_METHOD_DEF_OR_REF] * 2;
            break;
        case IRON_TABLE_MODULE_REF:
            size = str_size;
            break;
        case IRON_TABLE_TYPE_SPEC:
            size = blob_size;
            break;
        case IRON_TABLE_IMPL_MAP:
            size = 2 + meta->coded_index_sizes[IRON_CODED_MEMBER_FORWARDED] +
                   str_size + meta->table_index_sizes[IRON_TABLE_MODULE_REF];
            break;
        case IRON_TABLE_FIELD_RVA:
            size = 4 + meta->table_index_sizes[IRON_TABLE_FIELD];
            break;
        case IRON_TABLE_ENC_LOG:
            size = 8;
            break;
        case IRON_TABLE_ENC_MAP:
            size = 4;
            break;
        case IRON_TABLE_ASSEMBLY:
            size = 4 + 2 * 4 + 4 + blob_size + str_size * 2;
            break;
        case IRON_TABLE_ASSEMBLY_PROCESSOR:
            size = 4;
            break;
        case IRON_TABLE_ASSEMBLY_OS:
            size = 12;
            break;
        case IRON_TABLE_ASSEMBLY_REF:
            size = 2 * 4 + 4 + blob_size * 2 + str_size * 2;
            break;
        case IRON_TABLE_ASSEMBLY_REF_PROCESSOR:
            size = 4 + meta->table_index_sizes[IRON_TABLE_ASSEMBLY_REF];
            break;
        case IRON_TABLE_ASSEMBLY_REF_OS:
            size = 12 + meta->table_index_sizes[IRON_TABLE_ASSEMBLY_REF];
            break;
        case IRON_TABLE_FILE:
            size = 4 + str_size + blob_size;
            break;
        case IRON_TABLE_EXPORTED_TYPE:
            size = 4 + 4 + str_size * 2 +
                   meta->coded_index_sizes[IRON_CODED_IMPLEMENTATION];
            break;
        case IRON_TABLE_MANIFEST_RESOURCE:
            size = 4 + 4 + str_size +
                   meta->coded_index_sizes[IRON_CODED_IMPLEMENTATION];
            break;
        case IRON_TABLE_NESTED_CLASS:
            size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF] * 2;
            break;
        case IRON_TABLE_GENERIC_PARAM:
            size = 2 + 2 + meta->coded_index_sizes[IRON_CODED_TYPE_OR_METHOD_DEF] +
                   str_size;
            break;
        case IRON_TABLE_METHOD_SPEC:
            size = meta->coded_index_sizes[IRON_CODED_METHOD_DEF_OR_REF] + blob_size;
            break;
        case IRON_TABLE_GENERIC_PARAM_CONSTRAINT:
            size = meta->table_index_sizes[IRON_TABLE_GENERIC_PARAM] +
                   meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
            break;
        default:
            size = 0;
            break;
    }
    
    return size;
}

static iron_result_t parse_tables_stream(iron_metadata_t *meta)
{
    const iron_u8 *ptr;
    const iron_u8 *stream_end;
    iron_tables_header_t header;
    iron_u8 i;
    iron_u64 valid;
    const iron_u8 *row_data;
    
    if (!meta->streams[IRON_STREAM_TABLES].data) {
        return IRON_ERROR(IRON_ERR_INVALID_STREAM, "No tables stream");
    }
    
    ptr = meta->streams[IRON_STREAM_TABLES].data;
    stream_end = ptr + meta->streams[IRON_STREAM_TABLES].size;
    if (meta->streams[IRON_STREAM_TABLES].size < 24) {
        return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Tables stream header is truncated");
    }
    
    /* Read tables header */
    header.reserved = iron_read_u32_le(ptr);
    header.major_version = ptr[4];
    header.minor_version = ptr[5];
    header.heap_sizes = ptr[6];
    header.reserved2 = ptr[7];
    header.valid = iron_read_u64_le(ptr + 8);
    header.sorted = iron_read_u64_le(ptr + 16);
    
    ptr += 24;
    
    /* Set heap index sizes */
    meta->string_index_large = (header.heap_sizes & IRON_HEAP_STRING_LARGE) != 0;
    meta->guid_index_large = (header.heap_sizes & IRON_HEAP_GUID_LARGE) != 0;
    meta->blob_index_large = (header.heap_sizes & IRON_HEAP_BLOB_LARGE) != 0;
    
    /* Read row counts for valid tables */
    valid = header.valid;
    if ((valid >> IRON_TABLE_COUNT) != 0) {
        return IRON_ERROR(IRON_ERR_INVALID_TABLE, "Tables stream contains unsupported reserved tables");
    }
    for (i = 0; i < IRON_TABLE_COUNT; i++) {
        if (valid & ((iron_u64)1 << i)) {
            if ((iron_size)(stream_end - ptr) < sizeof(iron_u32)) {
                return IRON_ERROR(IRON_ERR_INVALID_STREAM, "Tables row counts are truncated");
            }
            meta->tables[i].row_count = iron_read_u32_le(ptr);
            ptr += 4;
        } else {
            meta->tables[i].row_count = 0;
        }
    }
    
    /* Compute index sizes */
    for (i = 0; i < IRON_TABLE_COUNT; i++) {
        meta->table_index_sizes[i] = compute_table_index_size(meta, (iron_table_id_t)i);
    }
    for (i = 0; i < IRON_CODED_COUNT; i++) {
        meta->coded_index_sizes[i] = compute_coded_index_size(meta, (iron_coded_index_t)i);
    }
    
    /* Compute row sizes and set data pointers */
    row_data = ptr;
    for (i = 0; i < IRON_TABLE_COUNT; i++) {
        if (meta->tables[i].row_count > 0) {
            iron_size table_size;

            meta->tables[i].row_size = compute_row_size(meta, (iron_table_id_t)i);
            if (meta->tables[i].row_size == 0 || !iron_size_mul_add(meta->tables[i].row_count, meta->tables[i].row_size, 0, &table_size)) {
                return IRON_ERROR(IRON_ERR_INVALID_TABLE, "Invalid metadata table row size");
            }

            if (table_size > (iron_size)(stream_end - row_data)) {
                return IRON_ERROR(IRON_ERR_INVALID_TABLE, "Metadata table exceeds the tables stream");
            }
            meta->tables[i].data = row_data;
            row_data += table_size;
        }
    }
    
    return IRON_SUCCESS;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

iron_result_t iron_metadata_init(iron_metadata_t *meta,
                                  const iron_pe_image_t *image,
                                  iron_allocator_t *alloc)
{
    iron_result_t result;
    const iron_u8 *metadata_ptr;
    iron_metadata_header_t header;
    iron_u16 stream_count;
    const iron_u8 *stream_headers;
    iron_size metadata_available;
    iron_size version_padded_size;
    
    if (!meta || !image) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    if (!image->has_cli_header) {
        return IRON_ERROR(IRON_ERR_NOT_CLI_IMAGE, "Not a CLI image");
    }
    
    memset(meta, 0, sizeof(iron_metadata_t));
    meta->allocator = alloc ? alloc : iron_system_allocator();
    meta->image = image;
    
    /* Get metadata root */
    if (!iron_pe_rva_to_span(image, image->cli_header.metadata.virtual_address, &metadata_ptr, &metadata_available)) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Cannot locate metadata");
    }

    if (image->cli_header.metadata.size < 20 || image->cli_header.metadata.size > metadata_available) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Metadata directory is truncated");
    }
    
    meta->base = metadata_ptr;
    meta->size = image->cli_header.metadata.size;
    
    /* Read metadata header */
    header.signature = iron_read_u32_le(metadata_ptr);
    if (header.signature != IRON_METADATA_SIGNATURE) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Invalid metadata signature");
    }
    
    header.major_version = iron_read_u16_le(metadata_ptr + 4);
    header.minor_version = iron_read_u16_le(metadata_ptr + 6);
    header.reserved = iron_read_u32_le(metadata_ptr + 8);
    header.version_length = iron_read_u32_le(metadata_ptr + 12);

    if ((iron_size)header.version_length > meta->size - 16 || header.version_length > (iron_u32)-1 - 3) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Metadata version string is truncated");
    }
    
    /* Copy version string */
    if (header.version_length > 0) {
        iron_size copy_size;

        copy_size = header.version_length;
        if (copy_size >= sizeof(meta->version)) {
            copy_size = sizeof(meta->version) - 1;
        }
        memcpy(meta->version, metadata_ptr + 16, copy_size);
        meta->version[copy_size] = '\0';
    }
    
    /* Skip to stream count (after version string, aligned to 4 bytes) */
    version_padded_size = ((iron_size)header.version_length + 3) & ~(iron_size)3;
    if (version_padded_size > meta->size - 16 || meta->size - 16 - version_padded_size < 4) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "Metadata stream header is truncated");
    }
    stream_headers = metadata_ptr + 16 + version_padded_size;
    
    /* Read flags (2 bytes) and stream count (2 bytes) */
    stream_count = iron_read_u16_le(stream_headers + 2);
    stream_headers += 4;
    
    /* Parse streams */
    result = parse_streams(meta, stream_headers, 
                          meta->size - (stream_headers - metadata_ptr),
                          stream_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    
    /* II.24.2.3: a #Strings heap starts with the empty string. */
    if (meta->streams[IRON_STREAM_STRINGS].data &&
        (meta->streams[IRON_STREAM_STRINGS].size == 0 || meta->streams[IRON_STREAM_STRINGS].data[0] != 0)) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "The #Strings heap does not start with the empty string");
    }

    /* Parse tables stream */
    result = parse_tables_stream(meta);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    verify_sorted_tables(meta);
    result = verify_lists(meta);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    /* Type definitions and references have names (II.22.37, II.22.38), so they need a #Strings heap. */
    if (!meta->streams[IRON_STREAM_STRINGS].data &&
        (meta->tables[IRON_TABLE_TYPE_DEF].row_count != 0 || meta->tables[IRON_TABLE_TYPE_REF].row_count != 0)) {
        return IRON_ERROR(IRON_ERR_INVALID_METADATA, "The metadata has type rows but no #Strings heap");
    }
    
    return IRON_SUCCESS;
}

void iron_metadata_free(iron_metadata_t *meta)
{
    if (!meta) return;
    memset(meta, 0, sizeof(iron_metadata_t));
}

const char *iron_metadata_get_string(const iron_metadata_t *meta, iron_u32 index)
{
    const iron_u8 *string_data;
    iron_size remaining;

    if (!meta || !meta->streams[IRON_STREAM_STRINGS].data || index >= meta->streams[IRON_STREAM_STRINGS].size) {
        return NULL;
    }

    string_data = meta->streams[IRON_STREAM_STRINGS].data + index;
    remaining = meta->streams[IRON_STREAM_STRINGS].size - index;
    return memchr(string_data, '\0', remaining) ? (const char *)string_data : NULL;
}

static iron_result_t read_heap_blob(const iron_u8 *heap,
                                    iron_size heap_size,
                                    iron_u32 index,
                                    const iron_u8 **out_data,
                                    iron_u32 *out_size,
                                    iron_error_t invalid_error,
                                    const char *invalid_message)
{
    const iron_u8 *ptr;
    iron_size remaining;
    iron_u32 blob_size;
    iron_u8 prefix_size;

    if (!heap || !out_data || !out_size || index >= heap_size) {
        return IRON_ERROR(invalid_error, invalid_message);
    }

    ptr = heap + index;
    remaining = heap_size - index;
    if (ptr[0] < 0x80) {
        prefix_size = 1;
        blob_size = ptr[0];
    } else if (ptr[0] < 0xC0) {
        if (remaining < 2) {
            return IRON_ERROR(invalid_error, invalid_message);
        }
        prefix_size = 2;
        blob_size = ((iron_u32)(ptr[0] & 0x3F) << 8) | ptr[1];
    } else if (ptr[0] < 0xE0) {
        if (remaining < 4) {
            return IRON_ERROR(invalid_error, invalid_message);
        }
        prefix_size = 4;
        blob_size = ((iron_u32)(ptr[0] & 0x1F) << 24) | ((iron_u32)ptr[1] << 16) | ((iron_u32)ptr[2] << 8) | ptr[3];
    } else {
        return IRON_ERROR(invalid_error, invalid_message);
    }

    if ((iron_size)prefix_size > remaining || (iron_size)blob_size > remaining - prefix_size) {
        return IRON_ERROR(invalid_error, invalid_message);
    }

    *out_data = ptr + prefix_size;
    *out_size = blob_size;
    return IRON_SUCCESS;
}

iron_result_t iron_metadata_get_user_string(const iron_metadata_t *meta,
                                             iron_u32 index,
                                             const iron_u16 **out_str,
                                             iron_u32 *out_len)
{
    const iron_u8 *data = NULL;
    iron_u32 blob_len = 0;
    iron_result_t result;
    
    if (!meta || !out_str || !out_len) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    result = read_heap_blob(meta->streams[IRON_STREAM_US].data, meta->streams[IRON_STREAM_US].size, index, &data, &blob_len,
                            IRON_ERR_INVALID_STRING, "Invalid user string blob");
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    if (blob_len == 0 || (blob_len & 1) == 0) {
        return IRON_ERROR(IRON_ERR_INVALID_STRING, "Invalid user string byte length");
    }
    
    /* User strings have a trailing byte, actual char count is (len-1)/2 */
    *out_str = (const iron_u16 *)data;
    *out_len = (blob_len - 1) / 2;
    
    return IRON_SUCCESS;
}

const iron_u8 *iron_metadata_get_guid(const iron_metadata_t *meta, iron_u32 index)
{
    iron_size offset;

    if (!meta || !meta->streams[IRON_STREAM_GUID].data) return NULL;
    if (index == 0) return NULL; /* GUID indices are 1-based */
    index--; /* Convert to 0-based */
    if (!iron_size_mul_add(index, IRON_METADATA_GUID_SIZE, 0, &offset)) return NULL;
    if (offset > meta->streams[IRON_STREAM_GUID].size || meta->streams[IRON_STREAM_GUID].size - offset < IRON_METADATA_GUID_SIZE) return NULL;
    return meta->streams[IRON_STREAM_GUID].data + offset;
}

iron_result_t iron_metadata_get_blob(const iron_metadata_t *meta,
                                      iron_u32 index,
                                      const iron_u8 **out_data,
                                      iron_u32 *out_size)
{
    if (!meta || !out_data || !out_size) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }

    return read_heap_blob(meta->streams[IRON_STREAM_BLOB].data, meta->streams[IRON_STREAM_BLOB].size, index, out_data, out_size,
                          IRON_ERR_INVALID_BLOB, "Invalid blob index or length");
}

iron_u32 iron_metadata_table_rows(const iron_metadata_t *meta, iron_table_id_t table)
{
    if (!meta || table >= IRON_TABLE_COUNT) return 0;
    return meta->tables[table].row_count;
}

iron_token_t iron_metadata_decode_coded(const iron_metadata_t *meta,
                                         iron_coded_index_t type,
                                         iron_u32 coded)
{
    const coded_index_info_t *info;
    iron_u32 tag, index;
    iron_table_id_t table;
    
    if (!meta || type >= IRON_CODED_COUNT) return IRON_TOKEN_NIL;
    
    info = &g_coded_index_info[type];
    tag = coded & ((1 << info->tag_bits) - 1);
    index = coded >> info->tag_bits;
    
    if (tag >= info->table_count) return IRON_TOKEN_NIL;
    table = info->tables[tag];
    if (table == 0xFF) return IRON_TOKEN_NIL;
    
    return IRON_MAKE_TOKEN(table, index);
}

iron_bool iron_metadata_encode_coded(const iron_metadata_t *meta, iron_coded_index_t type, iron_token_t token, iron_u32 *coded)
{
    const coded_index_info_t *info;
    iron_u32 tag;
    iron_u32 index;

    if (!meta || !coded || type >= IRON_CODED_COUNT) {
        return IRON_FALSE;
    }
    info = &g_coded_index_info[type];
    index = IRON_TOKEN_INDEX(token);
    if (index > (UINT32_MAX >> info->tag_bits)) {
        return IRON_FALSE;
    }
    for (tag = 0; tag < info->table_count; tag++) {
        if (info->tables[tag] != 0xFF && info->tables[tag] == (iron_table_id_t)IRON_TOKEN_TABLE(token)) {
            *coded = (index << info->tag_bits) | tag;
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

/* Offset and size of the primary-key column of each table II.22 requires sorted: ClassLayout, Constant,
 * CustomAttribute, DeclSecurity, FieldLayout, FieldMarshal, FieldRVA, GenericParam, GenericParamConstraint, ImplMap,
 * InterfaceImpl, MethodImpl, MethodSemantics and NestedClass. IRON_FALSE for any other table, which
 * iron_metadata_key_rows then scans whole. */
static iron_bool sorted_table_key_column(const iron_metadata_t *meta, iron_table_id_t table, iron_u32 *offset, iron_u32 *size)
{
    switch (table) {
        case IRON_TABLE_CLASS_LAYOUT:
            *offset = 6;
            *size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            return IRON_TRUE;
        case IRON_TABLE_CONSTANT:
            *offset = 2;
            *size = meta->coded_index_sizes[IRON_CODED_HAS_CONSTANT];
            return IRON_TRUE;
        case IRON_TABLE_CUSTOM_ATTRIBUTE:
            *offset = 0;
            *size = meta->coded_index_sizes[IRON_CODED_HAS_CUSTOM_ATTRIBUTE];
            return IRON_TRUE;
        case IRON_TABLE_DECL_SECURITY:
            *offset = 2;
            *size = meta->coded_index_sizes[IRON_CODED_HAS_DECL_SECURITY];
            return IRON_TRUE;
        case IRON_TABLE_FIELD_LAYOUT:
            *offset = 4;
            *size = meta->table_index_sizes[IRON_TABLE_FIELD];
            return IRON_TRUE;
        case IRON_TABLE_FIELD_MARSHAL:
            *offset = 0;
            *size = meta->coded_index_sizes[IRON_CODED_HAS_FIELD_MARSHAL];
            return IRON_TRUE;
        case IRON_TABLE_FIELD_RVA:
            *offset = 4;
            *size = meta->table_index_sizes[IRON_TABLE_FIELD];
            return IRON_TRUE;
        case IRON_TABLE_IMPL_MAP:
            *offset = 2;
            *size = meta->coded_index_sizes[IRON_CODED_MEMBER_FORWARDED];
            return IRON_TRUE;
        case IRON_TABLE_GENERIC_PARAM:
            *offset = 4;
            *size = meta->coded_index_sizes[IRON_CODED_TYPE_OR_METHOD_DEF];
            return IRON_TRUE;
        case IRON_TABLE_GENERIC_PARAM_CONSTRAINT:
            *offset = 0;
            *size = meta->table_index_sizes[IRON_TABLE_GENERIC_PARAM];
            return IRON_TRUE;
        case IRON_TABLE_INTERFACE_IMPL:
            *offset = 0;
            *size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            return IRON_TRUE;
        case IRON_TABLE_METHOD_IMPL:
            *offset = 0;
            *size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            return IRON_TRUE;
        case IRON_TABLE_METHOD_SEMANTICS:
            *offset = 2 + meta->table_index_sizes[IRON_TABLE_METHOD_DEF];
            *size = meta->coded_index_sizes[IRON_CODED_HAS_SEMANTICS];
            return IRON_TRUE;
        case IRON_TABLE_NESTED_CLASS:
            *offset = 0;
            *size = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            return IRON_TRUE;
        default:
            return IRON_FALSE;
    }
}

static iron_u32 sorted_table_key(const iron_metadata_t *meta, iron_table_id_t table, iron_u32 row, iron_u32 offset, iron_u32 size)
{
    const iron_u8 *data = meta->tables[table].data + (iron_size)(row - 1) * meta->tables[table].row_size + offset;

    return size == 2 ? iron_read_u16_le(data) : iron_read_u32_le(data);
}

/* Owner table, child table and offset of a list column. */
static void list_column(const iron_metadata_t *meta, iron_metadata_list_t list, iron_table_id_t *owner, iron_table_id_t *child, iron_u32 *offset)
{
    iron_u32 string_size = meta->string_index_large ? 4u : 2u;
    iron_u32 blob_size = meta->blob_index_large ? 4u : 2u;

    switch (list) {
        case IRON_METADATA_LIST_TYPE_FIELDS:
            *owner = IRON_TABLE_TYPE_DEF;
            *child = IRON_TABLE_FIELD;
            *offset = 4 + 2 * string_size + meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF];
            break;
        case IRON_METADATA_LIST_TYPE_METHODS:
            *owner = IRON_TABLE_TYPE_DEF;
            *child = IRON_TABLE_METHOD_DEF;
            *offset = 4 + 2 * string_size + meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF] + meta->table_index_sizes[IRON_TABLE_FIELD];
            break;
        case IRON_METADATA_LIST_METHOD_PARAMS:
            *owner = IRON_TABLE_METHOD_DEF;
            *child = IRON_TABLE_PARAM;
            *offset = 4 + 2 + 2 + string_size + blob_size;
            break;
        case IRON_METADATA_LIST_PROPERTY_MAP:
            *owner = IRON_TABLE_PROPERTY_MAP;
            *child = IRON_TABLE_PROPERTY;
            *offset = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            break;
        default:
            *owner = IRON_TABLE_EVENT_MAP;
            *child = IRON_TABLE_EVENT;
            *offset = meta->table_index_sizes[IRON_TABLE_TYPE_DEF];
            break;
    }
}

static iron_u32 list_start(const iron_metadata_t *meta, iron_table_id_t owner, iron_table_id_t child, iron_u32 offset, iron_u32 row)
{
    const iron_u8 *data = meta->tables[owner].data + (iron_size)(row - 1) * meta->tables[owner].row_size + offset;

    return meta->table_index_sizes[child] == 2 ? iron_read_u16_le(data) : iron_read_u32_le(data);
}

static iron_result_t verify_lists(const iron_metadata_t *meta)
{
    iron_u32 list;

    for (list = 0; list < IRON_METADATA_LIST_COUNT; list++) {
        iron_table_id_t owner;
        iron_table_id_t child;
        iron_u32 offset;
        iron_u32 row;
        iron_u32 previous = 1;

        list_column(meta, (iron_metadata_list_t)list, &owner, &child, &offset);
        if (meta->tables[owner].row_count == 0) {
            continue;
        }
        if (!meta->tables[owner].data || offset + meta->table_index_sizes[child] > meta->tables[owner].row_size) {
            return IRON_ERROR(IRON_ERR_INVALID_METADATA, "A list column lies outside its table row");
        }
        for (row = 1; row <= meta->tables[owner].row_count; row++) {
            iron_u32 start = list_start(meta, owner, child, offset, row);

            if (start < previous || start > meta->tables[child].row_count + 1) {
                return IRON_ERROR(IRON_ERR_INVALID_METADATA, "A list column decreases or points past its child table");
            }
            previous = start;
        }
    }
    return IRON_SUCCESS;
}

iron_u32 iron_metadata_list_owner(const iron_metadata_t *meta, iron_metadata_list_t list, iron_u32 row)
{
    iron_table_id_t owner;
    iron_table_id_t child;
    iron_u32 offset;
    iron_u32 owner_count;
    iron_u32 low;
    iron_u32 high;

    if (!meta || list >= IRON_METADATA_LIST_COUNT || row == 0) {
        return 0;
    }
    list_column(meta, list, &owner, &child, &offset);
    owner_count = meta->tables[owner].row_count;
    if (row > meta->tables[child].row_count || owner_count == 0 || !meta->tables[owner].data ||
        offset + meta->table_index_sizes[child] > meta->tables[owner].row_size) {
        return 0;
    }

    /* The first owner whose list starts after row; the one before it owns row. */
    low = 1;
    high = owner_count + 1;
    while (low < high) {
        iron_u32 middle = low + (high - low) / 2;

        if (list_start(meta, owner, child, offset, middle) <= row) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low > 1 ? low - 1 : 0;
}

/* Records which sorted-by-key tables the image really keeps sorted, so lookups can trust a binary search. */
static void verify_sorted_tables(iron_metadata_t *meta)
{
    iron_u32 table;

    meta->verified_sorted_tables = 0;
    for (table = 0; table < IRON_TABLE_COUNT; table++) {
        iron_u32 offset;
        iron_u32 size;
        iron_u32 row;
        iron_u32 previous = 0;

        if (!sorted_table_key_column(meta, (iron_table_id_t)table, &offset, &size) || !meta->tables[table].data ||
            offset + size > meta->tables[table].row_size) {
            continue;
        }
        for (row = 1; row <= meta->tables[table].row_count; row++) {
            iron_u32 key = sorted_table_key(meta, (iron_table_id_t)table, row, offset, size);

            if (key < previous) {
                break;
            }
            previous = key;
        }
        if (row > meta->tables[table].row_count) {
            meta->verified_sorted_tables |= (iron_u64)1 << table;
        }
    }
}

void iron_metadata_key_rows(const iron_metadata_t *meta, iron_table_id_t table, iron_u32 key, iron_u32 *first, iron_u32 *last)
{
    iron_u32 offset;
    iron_u32 size;
    iron_u32 low;
    iron_u32 high;

    *first = 1;
    *last = meta && table < IRON_TABLE_COUNT ? meta->tables[table].row_count + 1 : 1;
    if (!meta || table >= IRON_TABLE_COUNT || (meta->verified_sorted_tables & ((iron_u64)1 << table)) == 0 ||
        !sorted_table_key_column(meta, table, &offset, &size)) {
        return;
    }

    /* Lower bound: the first row whose key is >= key. */
    low = 1;
    high = meta->tables[table].row_count + 1;
    while (low < high) {
        iron_u32 middle = low + (high - low) / 2;

        if (sorted_table_key(meta, table, middle, offset, size) < key) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    *first = low;
    /* Upper bound: the first row whose key is > key. */
    high = meta->tables[table].row_count + 1;
    while (low < high) {
        iron_u32 middle = low + (high - low) / 2;

        if (sorted_table_key(meta, table, middle, offset, size) <= key) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    *last = low;
}

/* ============================================================================
 * Row Reading
 * ============================================================================ */

iron_result_t iron_metadata_read_row(const iron_metadata_t *meta,
                                      iron_token_t token,
                                      void *out_row)
{
    iron_table_id_t table;
    iron_u32 index;
    const iron_u8 *ptr;
    iron_u8 str_size, guid_size, blob_size;
    
    if (!meta || !out_row) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    table = (iron_table_id_t)IRON_TOKEN_TABLE(token);
    index = IRON_TOKEN_INDEX(token);
    
    if (table >= IRON_TABLE_COUNT || index == 0 || 
        index > meta->tables[table].row_count) {
        return IRON_ERROR(IRON_ERR_INVALID_TOKEN, "Invalid token");
    }
    
    ptr = meta->tables[table].data + (index - 1) * meta->tables[table].row_size;
    
    str_size = meta->string_index_large ? 4 : 2;
    guid_size = meta->guid_index_large ? 4 : 2;
    blob_size = meta->blob_index_large ? 4 : 2;
    
    switch (table) {
        case IRON_TABLE_MODULE: {
            iron_module_row_t *row = (iron_module_row_t *)out_row;
            row->generation = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            row->mvid = read_index(&ptr, guid_size);
            row->enc_id = read_index(&ptr, guid_size);
            row->enc_base_id = read_index(&ptr, guid_size);
            break;
        }
        case IRON_TABLE_TYPE_REF: {
            iron_type_ref_row_t *row = (iron_type_ref_row_t *)out_row;
            row->resolution_scope = read_index(&ptr, 
                meta->coded_index_sizes[IRON_CODED_RESOLUTION_SCOPE]);
            row->name = read_index(&ptr, str_size);
            row->namespace_ = read_index(&ptr, str_size);
            break;
        }
        case IRON_TABLE_TYPE_DEF: {
            iron_type_def_row_t *row = (iron_type_def_row_t *)out_row;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->name = read_index(&ptr, str_size);
            row->namespace_ = read_index(&ptr, str_size);
            row->extends = read_index(&ptr, 
                meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF]);
            row->field_list = read_index(&ptr, 
                meta->table_index_sizes[IRON_TABLE_FIELD]);
            row->method_list = read_index(&ptr, 
                meta->table_index_sizes[IRON_TABLE_METHOD_DEF]);
            break;
        }
        case IRON_TABLE_FIELD_PTR: {
            iron_field_ptr_row_t *row = (iron_field_ptr_row_t *)out_row;
            row->field = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_FIELD]);
            break;
        }
        case IRON_TABLE_FIELD: {
            iron_field_row_t *row = (iron_field_row_t *)out_row;
            row->flags = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            row->signature = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_METHOD_PTR: {
            iron_method_ptr_row_t *row = (iron_method_ptr_row_t *)out_row;
            row->method = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_METHOD_DEF]);
            break;
        }
        case IRON_TABLE_METHOD_DEF: {
            iron_method_def_row_t *row = (iron_method_def_row_t *)out_row;
            row->rva = iron_read_u32_le(ptr); ptr += 4;
            row->impl_flags = iron_read_u16_le(ptr); ptr += 2;
            row->flags = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            row->signature = read_index(&ptr, blob_size);
            row->param_list = read_index(&ptr, 
                meta->table_index_sizes[IRON_TABLE_PARAM]);
            break;
        }
        case IRON_TABLE_PARAM_PTR: {
            iron_param_ptr_row_t *row = (iron_param_ptr_row_t *)out_row;
            row->param = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_PARAM]);
            break;
        }
        case IRON_TABLE_PARAM: {
            iron_param_row_t *row = (iron_param_row_t *)out_row;
            row->flags = iron_read_u16_le(ptr); ptr += 2;
            row->sequence = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            break;
        }
        case IRON_TABLE_INTERFACE_IMPL: {
            iron_interface_impl_row_t *row = (iron_interface_impl_row_t *)out_row;
            row->class_ = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            row->interface_ = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF]);
            break;
        }
        case IRON_TABLE_CONSTANT: {
            iron_constant_row_t *row = (iron_constant_row_t *)out_row;
            row->type = ptr[0];
            row->padding = ptr[1];
            ptr += 2;
            row->parent = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_HAS_CONSTANT]);
            row->value = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_CUSTOM_ATTRIBUTE: {
            iron_custom_attribute_row_t *row = (iron_custom_attribute_row_t *)out_row;
            row->parent = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_HAS_CUSTOM_ATTRIBUTE]);
            row->type = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_CUSTOM_ATTRIBUTE_TYPE]);
            row->value = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_FIELD_MARSHAL: {
            iron_field_marshal_row_t *row = (iron_field_marshal_row_t *)out_row;
            row->parent = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_HAS_FIELD_MARSHAL]);
            row->native_type = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_DECL_SECURITY: {
            iron_decl_security_row_t *row = (iron_decl_security_row_t *)out_row;
            row->action = iron_read_u16_le(ptr); ptr += 2;
            row->parent = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_HAS_DECL_SECURITY]);
            row->permission_set = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_CLASS_LAYOUT: {
            iron_class_layout_row_t *row = (iron_class_layout_row_t *)out_row;
            row->packing_size = iron_read_u16_le(ptr); ptr += 2;
            row->class_size = iron_read_u32_le(ptr); ptr += 4;
            row->parent = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            break;
        }
        case IRON_TABLE_FIELD_LAYOUT: {
            iron_field_layout_row_t *row = (iron_field_layout_row_t *)out_row;
            row->offset = iron_read_u32_le(ptr); ptr += 4;
            row->field = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_FIELD]);
            break;
        }
        case IRON_TABLE_ASSEMBLY: {
            iron_assembly_row_t *row = (iron_assembly_row_t *)out_row;
            row->hash_alg_id = iron_read_u32_le(ptr); ptr += 4;
            row->major_version = iron_read_u16_le(ptr); ptr += 2;
            row->minor_version = iron_read_u16_le(ptr); ptr += 2;
            row->build_number = iron_read_u16_le(ptr); ptr += 2;
            row->revision_number = iron_read_u16_le(ptr); ptr += 2;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->public_key = read_index(&ptr, blob_size);
            row->name = read_index(&ptr, str_size);
            row->culture = read_index(&ptr, str_size);
            break;
        }
        case IRON_TABLE_ASSEMBLY_PROCESSOR: {
            iron_assembly_processor_row_t *row = (iron_assembly_processor_row_t *)out_row;
            row->processor = iron_read_u32_le(ptr); ptr += 4;
            break;
        }
        case IRON_TABLE_ASSEMBLY_OS: {
            iron_assembly_os_row_t *row = (iron_assembly_os_row_t *)out_row;
            row->os_platform_id = iron_read_u32_le(ptr); ptr += 4;
            row->os_major_version = iron_read_u32_le(ptr); ptr += 4;
            row->os_minor_version = iron_read_u32_le(ptr); ptr += 4;
            break;
        }
        case IRON_TABLE_ASSEMBLY_REF: {
            iron_assembly_ref_row_t *row = (iron_assembly_ref_row_t *)out_row;
            row->major_version = iron_read_u16_le(ptr); ptr += 2;
            row->minor_version = iron_read_u16_le(ptr); ptr += 2;
            row->build_number = iron_read_u16_le(ptr); ptr += 2;
            row->revision_number = iron_read_u16_le(ptr); ptr += 2;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->public_key_or_token = read_index(&ptr, blob_size);
            row->name = read_index(&ptr, str_size);
            row->culture = read_index(&ptr, str_size);
            row->hash_value = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_ASSEMBLY_REF_PROCESSOR: {
            iron_assembly_ref_processor_row_t *row = (iron_assembly_ref_processor_row_t *)out_row;
            row->processor = iron_read_u32_le(ptr); ptr += 4;
            row->assembly_ref = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_ASSEMBLY_REF]);
            break;
        }
        case IRON_TABLE_ASSEMBLY_REF_OS: {
            iron_assembly_ref_os_row_t *row = (iron_assembly_ref_os_row_t *)out_row;
            row->os_platform_id = iron_read_u32_le(ptr); ptr += 4;
            row->os_major_version = iron_read_u32_le(ptr); ptr += 4;
            row->os_minor_version = iron_read_u32_le(ptr); ptr += 4;
            row->assembly_ref = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_ASSEMBLY_REF]);
            break;
        }
        case IRON_TABLE_FILE: {
            iron_file_row_t *row = (iron_file_row_t *)out_row;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->name = read_index(&ptr, str_size);
            row->hash_value = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_EXPORTED_TYPE: {
            iron_exported_type_row_t *row = (iron_exported_type_row_t *)out_row;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->type_def_id = iron_read_u32_le(ptr); ptr += 4;
            row->name = read_index(&ptr, str_size);
            row->namespace_ = read_index(&ptr, str_size);
            row->implementation = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_IMPLEMENTATION]);
            break;
        }
        case IRON_TABLE_MANIFEST_RESOURCE: {
            iron_manifest_resource_row_t *row = (iron_manifest_resource_row_t *)out_row;
            row->offset = iron_read_u32_le(ptr); ptr += 4;
            row->flags = iron_read_u32_le(ptr); ptr += 4;
            row->name = read_index(&ptr, str_size);
            row->implementation = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_IMPLEMENTATION]);
            break;
        }
        case IRON_TABLE_NESTED_CLASS: {
            iron_nested_class_row_t *row = (iron_nested_class_row_t *)out_row;
            row->nested_class = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            row->enclosing_class = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            break;
        }
        case IRON_TABLE_GENERIC_PARAM: {
            iron_generic_param_row_t *row = (iron_generic_param_row_t *)out_row;
            row->number = iron_read_u16_le(ptr); ptr += 2;
            row->flags = iron_read_u16_le(ptr); ptr += 2;
            row->owner = read_index(&ptr, 
                meta->coded_index_sizes[IRON_CODED_TYPE_OR_METHOD_DEF]);
            row->name = read_index(&ptr, str_size);
            break;
        }
        case IRON_TABLE_MEMBER_REF: {
            iron_member_ref_row_t *row = (iron_member_ref_row_t *)out_row;
            row->class_ = read_index(&ptr, 
                meta->coded_index_sizes[IRON_CODED_MEMBER_REF_PARENT]);
            row->name = read_index(&ptr, str_size);
            row->signature = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_STANDALONE_SIG: {
            iron_standalone_sig_row_t *row = (iron_standalone_sig_row_t *)out_row;
            row->signature = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_EVENT_MAP: {
            iron_event_map_row_t *row = (iron_event_map_row_t *)out_row;
            row->parent = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            row->event_list = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_EVENT]);
            break;
        }
        case IRON_TABLE_EVENT_PTR: {
            iron_event_ptr_row_t *row = (iron_event_ptr_row_t *)out_row;
            row->event = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_EVENT]);
            break;
        }
        case IRON_TABLE_EVENT: {
            iron_event_row_t *row = (iron_event_row_t *)out_row;
            row->event_flags = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            row->event_type = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF]);
            break;
        }
        case IRON_TABLE_PROPERTY_MAP: {
            iron_property_map_row_t *row = (iron_property_map_row_t *)out_row;
            row->parent = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            row->property_list = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_PROPERTY]);
            break;
        }
        case IRON_TABLE_PROPERTY_PTR: {
            iron_property_ptr_row_t *row = (iron_property_ptr_row_t *)out_row;
            row->property = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_PROPERTY]);
            break;
        }
        case IRON_TABLE_PROPERTY: {
            iron_property_row_t *row = (iron_property_row_t *)out_row;
            row->flags = iron_read_u16_le(ptr); ptr += 2;
            row->name = read_index(&ptr, str_size);
            row->type = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_METHOD_SEMANTICS: {
            iron_method_semantics_row_t *row = (iron_method_semantics_row_t *)out_row;
            row->semantics = iron_read_u16_le(ptr); ptr += 2;
            row->method = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_METHOD_DEF]);
            row->association = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_HAS_SEMANTICS]);
            break;
        }
        case IRON_TABLE_METHOD_IMPL: {
            iron_method_impl_row_t *row = (iron_method_impl_row_t *)out_row;
            row->class_ = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_TYPE_DEF]);
            row->method_body = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_METHOD_DEF_OR_REF]);
            row->method_declaration = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_METHOD_DEF_OR_REF]);
            break;
        }
        case IRON_TABLE_MODULE_REF: {
            iron_module_ref_row_t *row = (iron_module_ref_row_t *)out_row;
            row->name = read_index(&ptr, str_size);
            break;
        }
        case IRON_TABLE_TYPE_SPEC: {
            iron_type_spec_row_t *row = (iron_type_spec_row_t *)out_row;
            row->signature = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_IMPL_MAP: {
            iron_impl_map_row_t *row = (iron_impl_map_row_t *)out_row;
            row->mapping_flags = iron_read_u16_le(ptr); ptr += 2;
            row->member_forwarded = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_MEMBER_FORWARDED]);
            row->import_name = read_index(&ptr, str_size);
            row->import_scope = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_MODULE_REF]);
            break;
        }
        case IRON_TABLE_FIELD_RVA: {
            iron_field_rva_row_t *row = (iron_field_rva_row_t *)out_row;
            row->rva = iron_read_u32_le(ptr); ptr += 4;
            row->field = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_FIELD]);
            break;
        }
        case IRON_TABLE_ENC_LOG: {
            iron_enc_log_row_t *row = (iron_enc_log_row_t *)out_row;
            row->token = iron_read_u32_le(ptr); ptr += 4;
            row->func_code = iron_read_u32_le(ptr); ptr += 4;
            break;
        }
        case IRON_TABLE_ENC_MAP: {
            iron_enc_map_row_t *row = (iron_enc_map_row_t *)out_row;
            row->token = iron_read_u32_le(ptr); ptr += 4;
            break;
        }
        case IRON_TABLE_METHOD_SPEC: {
            iron_method_spec_row_t *row = (iron_method_spec_row_t *)out_row;
            row->method = read_index(&ptr, 
                meta->coded_index_sizes[IRON_CODED_METHOD_DEF_OR_REF]);
            row->instantiation = read_index(&ptr, blob_size);
            break;
        }
        case IRON_TABLE_GENERIC_PARAM_CONSTRAINT: {
            iron_generic_param_constraint_row_t *row = (iron_generic_param_constraint_row_t *)out_row;
            row->owner = read_index(&ptr, meta->table_index_sizes[IRON_TABLE_GENERIC_PARAM]);
            row->constraint = read_index(&ptr, meta->coded_index_sizes[IRON_CODED_TYPE_DEF_OR_REF]);
            break;
        }
        default:
            return IRON_ERROR(IRON_ERR_INVALID_TABLE, "Unsupported metadata table identifier");
    }
    
    return IRON_SUCCESS;
}

iron_result_t iron_metadata_get_type_name(const iron_metadata_t *meta,
                                          iron_token_t token,
                                          const char **out_namespace,
                                          const char **out_name)
{
    iron_u32 table;

    if (!meta || !out_namespace || !out_name) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid type name parameters");
    }

    table = IRON_TOKEN_TABLE(token);
    if (table == IRON_TABLE_TYPE_DEF) {
        iron_type_def_row_t row;
        iron_result_t result;

        result = iron_metadata_read_row(meta, token, &row);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
        *out_namespace = iron_metadata_get_string(meta, row.namespace_);
        *out_name = iron_metadata_get_string(meta, row.name);
        return *out_name ? IRON_SUCCESS : IRON_ERROR(IRON_ERR_INVALID_STRING, "TypeDef name is invalid");
    }

    if (table == IRON_TABLE_TYPE_REF) {
        iron_type_ref_row_t row;
        iron_result_t result;

        result = iron_metadata_read_row(meta, token, &row);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
        *out_namespace = iron_metadata_get_string(meta, row.namespace_);
        *out_name = iron_metadata_get_string(meta, row.name);
        return *out_name ? IRON_SUCCESS : IRON_ERROR(IRON_ERR_INVALID_STRING, "TypeRef name is invalid");
    }

    return IRON_ERROR(IRON_ERR_INVALID_TOKEN, "Token is not a TypeDef or TypeRef");
}

/* ============================================================================
 * Signature Parsing
 * ============================================================================ */

void iron_sig_init(iron_sig_reader_t *reader, const iron_u8 *data, iron_size size)
{
    reader->data = data;
    reader->size = size;
    reader->pos = 0;
}

iron_result_t iron_sig_read_compressed_u32(iron_sig_reader_t *reader, iron_u32 *out)
{
    iron_u8 b;
    
    *out = 0;
    if (reader->pos >= reader->size) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Unexpected end of signature");
    }
    
    b = reader->data[reader->pos++];
    
    if ((b & 0x80) == 0) {
        *out = b;
    } else if ((b & 0xC0) == 0x80) {
        if (reader->pos >= reader->size) {
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Truncated compressed int");
        }
        *out = ((b & 0x3F) << 8) | reader->data[reader->pos++];
    } else if ((b & 0xE0) == 0xC0) {
        if (reader->pos + 2 >= reader->size) {
            return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Truncated compressed int");
        }
        *out = ((b & 0x1F) << 24) | 
               (reader->data[reader->pos] << 16) |
               (reader->data[reader->pos + 1] << 8) |
               reader->data[reader->pos + 2];
        reader->pos += 3;
    } else {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invalid compressed int");
    }
    
    return IRON_SUCCESS;
}

iron_result_t iron_sig_read_compressed_i32(iron_sig_reader_t *reader, iron_i32 *out)
{
    iron_u32 raw;
    iron_result_t result = iron_sig_read_compressed_u32(reader, &raw);
    if (!IRON_RESULT_OK(result)) return result;
    
    /* Decode signed value */
    if (raw & 1) {
        *out = -((iron_i32)(raw >> 1)) - 1;
    } else {
        *out = (iron_i32)(raw >> 1);
    }
    
    return IRON_SUCCESS;
}

iron_result_t iron_sig_read_element_type(iron_sig_reader_t *reader,
                                          iron_element_type_t *out)
{
    if (reader->pos >= reader->size) {
        return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Unexpected end of signature");
    }
    
    *out = (iron_element_type_t)reader->data[reader->pos++];
    return IRON_SUCCESS;
}

iron_result_t iron_sig_read_type_def_or_ref(iron_sig_reader_t *reader,
                                             iron_token_t *out)
{
    iron_u32 coded;
    iron_result_t result = iron_sig_read_compressed_u32(reader, &coded);
    if (!IRON_RESULT_OK(result)) return result;
    
    /* Decode TypeDefOrRefOrSpecEncoded */
    iron_u32 tag = coded & 0x03;
    iron_u32 index = coded >> 2;
    
    switch (tag) {
        case 0: *out = IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, index); break;
        case 1: *out = IRON_MAKE_TOKEN(IRON_TABLE_TYPE_REF, index); break;
        case 2: *out = IRON_MAKE_TOKEN(IRON_TABLE_TYPE_SPEC, index); break;
        default: return IRON_ERROR(IRON_ERR_INVALID_SIGNATURE, "Invalid type tag");
    }
    
    return IRON_SUCCESS;
}

iron_result_t iron_sig_read_method_header(iron_sig_reader_t *reader,
                                           iron_call_conv_t *out_calling_convention,
                                           iron_u32 *out_generic_param_count,
                                           iron_u32 *out_param_count)
{
    iron_call_conv_t calling_convention;
    iron_u32 generic_param_count;
    iron_u32 param_count;
    iron_result_t result;

    if (!reader || !out_calling_convention || !out_generic_param_count || !out_param_count || reader->pos >= reader->size) {
        return IRON_ERROR(IRON_ERR_INVALID_ARGUMENT, "Invalid method signature header parameters");
    }

    calling_convention = (iron_call_conv_t)reader->data[reader->pos++];
    generic_param_count = 0;
    if ((calling_convention & IRON_CALL_GENERIC) != 0) {
        result = iron_sig_read_compressed_u32(reader, &generic_param_count);
        if (!IRON_RESULT_OK(result)) {
            return result;
        }
    }

    result = iron_sig_read_compressed_u32(reader, &param_count);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    *out_calling_convention = calling_convention;
    *out_generic_param_count = generic_param_count;
    *out_param_count = param_count;
    return IRON_SUCCESS;
}

iron_bool iron_sig_has_more(const iron_sig_reader_t *reader)
{
    return reader->pos < reader->size;
}

/* ============================================================================
 * Method Body Parsing
 * ============================================================================ */

/* Distance from rva + offset to the next 4-byte boundary in RVA space, where method data sections start (II.25.4.5). */
static iron_size method_section_padding(iron_u32 rva, iron_size offset)
{
    return (iron_size)((4u - ((rva + (iron_u32)(offset & 3u)) & 3u)) & 3u);
}

static iron_bool clause_lies_in_code(const iron_exception_clause_t *clause, iron_u32 code_size)
{
    if (!iron_range_fits(code_size, clause->try_offset, clause->try_length) ||
        !iron_range_fits(code_size, clause->handler_offset, clause->handler_length)) {
        return IRON_FALSE;
    }
    return (clause->flags & IRON_EX_CLAUSE_FILTER) == 0 || clause->u.filter_offset < code_size;
}

/* Walks the method data sections that start at offset of a method of size available bytes at rva. Counts the
 * exception clauses into *count; when clauses is not NULL, also decodes them into it. */
static iron_result_t walk_method_sections(const iron_u8 *method, iron_size available, iron_u32 rva, iron_size offset,
                                          iron_u32 code_size, iron_exception_clause_t *clauses, iron_u32 *count)
{
    iron_u8 kind;

    *count = 0;
    do {
        iron_size data_size;
        iron_size clause_size;
        iron_size clause_offset;

        offset += method_section_padding(rva, offset);
        if (!iron_range_fits(available, offset, IRON_METHOD_SECT_HEADER_SIZE)) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Method data section extends past its image section");
        }
        kind = method[offset];
        if (kind & IRON_METHOD_SECT_FAT_FORMAT) {
            data_size = (iron_size)method[offset + 1] | ((iron_size)method[offset + 2] << 8) | ((iron_size)method[offset + 3] << 16);
            clause_size = IRON_METHOD_FAT_CLAUSE_SIZE;
        } else {
            data_size = method[offset + 1];
            clause_size = IRON_METHOD_SMALL_CLAUSE_SIZE;
        }
        if (data_size < IRON_METHOD_SECT_HEADER_SIZE || !iron_range_fits(available, offset, data_size)) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Invalid method data section size");
        }

        if (kind & IRON_METHOD_SECT_EH_TABLE) {
            for (clause_offset = IRON_METHOD_SECT_HEADER_SIZE; clause_size <= data_size - clause_offset; clause_offset += clause_size) {
                if (clauses) {
                    const iron_u8 *data = method + offset + clause_offset;
                    iron_exception_clause_t *clause = &clauses[*count];

                    if (kind & IRON_METHOD_SECT_FAT_FORMAT) {
                        clause->flags = iron_read_u32_le(data);
                        clause->try_offset = iron_read_u32_le(data + 4);
                        clause->try_length = iron_read_u32_le(data + 8);
                        clause->handler_offset = iron_read_u32_le(data + 12);
                        clause->handler_length = iron_read_u32_le(data + 16);
                        clause->u.class_token = iron_read_u32_le(data + 20);
                    } else {
                        clause->flags = iron_read_u16_le(data);
                        clause->try_offset = iron_read_u16_le(data + 2);
                        clause->try_length = data[4];
                        clause->handler_offset = iron_read_u16_le(data + 5);
                        clause->handler_length = data[7];
                        clause->u.class_token = iron_read_u32_le(data + 8);
                    }
                    if (!clause_lies_in_code(clause, code_size)) {
                        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Exception clause lies outside the method body");
                    }
                }
                (*count)++;
            }
        }
        offset += data_size;
    } while (kind & IRON_METHOD_SECT_MORE_SECTS);

    return IRON_SUCCESS;
}

iron_result_t iron_parse_method_body(const iron_pe_image_t *image,
                                      iron_u32 rva,
                                      iron_method_body_t *body,
                                      iron_allocator_t *alloc)
{
    const iron_u8 *ptr;
    iron_size available;
    iron_u8 header_byte;
    
    if (!image || !body) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    
    memset(body, 0, sizeof(iron_method_body_t));
    
    if (rva == 0) {
        return IRON_SUCCESS; /* Abstract/extern method */
    }
    
    if (!iron_pe_rva_to_span(image, rva, &ptr, &available)) {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Invalid method RVA");
    }
    
    header_byte = *ptr;
    
    if ((header_byte & 0x03) == IRON_METHOD_TINY_FORMAT) {
        body->is_fat = IRON_FALSE;
        body->max_stack = 8;
        body->code_size = header_byte >> 2;
        body->local_var_sig_token = 0;
        body->init_locals = IRON_FALSE;
        body->code = ptr + 1;
        body->exception_count = 0;
        body->exceptions = NULL;
        if (!iron_range_fits(available, 1, body->code_size)) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Method body extends past its image section");
        }
    } else if ((header_byte & 0x03) == IRON_METHOD_FAT_FORMAT) {
        iron_u16 flags_size;
        iron_size header_size;
        iron_u32 clause_count;
        iron_size clauses_size;
        iron_result_t result;
        
        if (available < IRON_METHOD_FAT_HEADER_SIZE) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Truncated fat method header");
        }
        body->is_fat = IRON_TRUE;
        
        flags_size = iron_read_u16_le(ptr);
        header_size = (iron_size)(flags_size >> 12) * 4;
        
        body->init_locals = (flags_size & IRON_METHOD_INIT_LOCALS) != 0;
        body->max_stack = iron_read_u16_le(ptr + 2);
        body->code_size = iron_read_u32_le(ptr + 4);
        body->local_var_sig_token = iron_read_u32_le(ptr + 8);
        if (header_size < IRON_METHOD_FAT_HEADER_SIZE || !iron_range_fits(available, header_size, body->code_size)) {
            return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Invalid fat method header or code size");
        }
        body->code = ptr + header_size;
        
        if (flags_size & IRON_METHOD_MORE_SECTS) {
            result = walk_method_sections(ptr, available, rva, header_size + body->code_size, body->code_size, NULL, &clause_count);
            if (!IRON_RESULT_OK(result)) {
                return result;
            }
            if (clause_count == 0) {
                return IRON_SUCCESS;
            }
            if (!iron_size_mul_add(clause_count, sizeof(iron_exception_clause_t), 0, &clauses_size)) {
                return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Exception table is too large");
            }
            body->exceptions = (iron_exception_clause_t *)iron_alloc(alloc ? alloc : iron_system_allocator(), clauses_size);
            if (!body->exceptions) {
                return IRON_ERROR(IRON_ERR_OUT_OF_MEMORY, "Failed to allocate exceptions");
            }
            body->exception_count = clause_count;
            result = walk_method_sections(ptr, available, rva, header_size + body->code_size, body->code_size, body->exceptions, &clause_count);
            if (!IRON_RESULT_OK(result)) {
                iron_free_method_body(body, alloc);
                return result;
            }
        }
    } else {
        return IRON_ERROR(IRON_ERR_INVALID_PROGRAM, "Invalid method header");
    }
    
    return IRON_SUCCESS;
}

void iron_free_method_body(iron_method_body_t *body, iron_allocator_t *alloc)
{
    if (!body) return;
    
    if (body->exceptions) {
        iron_free(alloc ? alloc : iron_system_allocator(), body->exceptions,
                  body->exception_count * sizeof(iron_exception_clause_t));
        body->exceptions = NULL;
    }
    body->exception_count = 0;
}
