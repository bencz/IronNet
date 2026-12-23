/*
 * IronNet CLR Interpreter
 * member_lists.c - The property and event lists of types (PropertyMap and EventMap, II.22.35 and II.22.12)
 */

#include "loader.h"
#include <string.h>

typedef struct member_list_tables {
    iron_table_id_t map;
    iron_table_id_t pointer;
    iron_table_id_t member;
    iron_metadata_list_t list;
} member_list_tables_t;

static const member_list_tables_t member_list_tables[IRON_MEMBER_LIST_KINDS] = {
    [IRON_MEMBER_PROPERTIES] = { IRON_TABLE_PROPERTY_MAP, IRON_TABLE_PROPERTY_PTR, IRON_TABLE_PROPERTY, IRON_METADATA_LIST_PROPERTY_MAP },
    [IRON_MEMBER_EVENTS] = { IRON_TABLE_EVENT_MAP, IRON_TABLE_EVENT_PTR, IRON_TABLE_EVENT, IRON_METADATA_LIST_EVENT_MAP },
};

/* The Parent and list columns of a PropertyMap or EventMap row. */
static iron_bool read_map_row(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 row, iron_u32 *parent, iron_u32 *list)
{
    if (kind == IRON_MEMBER_PROPERTIES) {
        iron_property_map_row_t map;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_PROPERTY_MAP, row), &map))) {
            return IRON_FALSE;
        }
        *parent = map.parent;
        *list = map.property_list;
    } else {
        iron_event_map_row_t map;

        if (!IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_EVENT_MAP, row), &map))) {
            return IRON_FALSE;
        }
        *parent = map.parent;
        *list = map.event_list;
    }
    return IRON_TRUE;
}

/* The map row of each TypeDef (0 for a type with no members of the kind), read once: II.22 does not require the map
 * tables to be sorted by parent. A type named by two map rows keeps the first. */
static const iron_u32 *map_rows_of_types(iron_assembly_t *assembly, iron_member_list_kind_t kind)
{
    iron_u32 type_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF);
    iron_u32 map_count = iron_metadata_table_rows(&assembly->metadata, member_list_tables[kind].map);
    iron_u32 *rows;
    iron_u32 row;

    if (assembly->member_maps[kind]) {
        return assembly->member_maps[kind];
    }
    rows = (iron_u32 *)iron_alloc(assembly->allocator, ((iron_size)type_count + 1) * sizeof(iron_u32));
    if (!rows) {
        return NULL;
    }
    memset(rows, 0, ((iron_size)type_count + 1) * sizeof(iron_u32));
    for (row = map_count; row >= 1; row--) {
        iron_u32 parent;
        iron_u32 list;

        if (read_map_row(assembly, kind, row, &parent, &list) && parent >= 1 && parent <= type_count) {
            rows[parent] = row;
        }
    }
    assembly->member_maps[kind] = rows;
    return rows;
}

iron_bool iron_member_list_range(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 type_row, iron_u32 *first, iron_u32 *end)
{
    const iron_u32 *rows = map_rows_of_types(assembly, kind);
    const member_list_tables_t *tables = &member_list_tables[kind];
    iron_u32 map_row;
    iron_u32 parent;
    iron_u32 next_parent;
    iron_u32 next_list;

    *first = 0;
    *end = 0;
    if (!rows) {
        return IRON_FALSE;
    }
    if (type_row == 0 || type_row > iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF) || rows[type_row] == 0) {
        return IRON_TRUE;
    }
    map_row = rows[type_row];
    if (!read_map_row(assembly, kind, map_row, &parent, first)) {
        return IRON_FALSE;
    }
    if (map_row < iron_metadata_table_rows(&assembly->metadata, tables->map)) {
        if (!read_map_row(assembly, kind, map_row + 1, &next_parent, &next_list)) {
            return IRON_FALSE;
        }
        *end = next_list;
    } else {
        iron_u32 pointer_count = iron_metadata_table_rows(&assembly->metadata, tables->pointer);

        *end = (pointer_count != 0 ? pointer_count : iron_metadata_table_rows(&assembly->metadata, tables->member)) + 1;
    }
    if (*end < *first) {
        *end = *first;
    }
    return IRON_TRUE;
}

iron_u32 iron_member_list_row(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 list_index)
{
    iron_table_id_t pointer = member_list_tables[kind].pointer;

    if (iron_metadata_table_rows(&assembly->metadata, pointer) != 0) {
        if (kind == IRON_MEMBER_PROPERTIES) {
            iron_property_ptr_row_t pointer_row;

            return IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(pointer, list_index), &pointer_row)) ? pointer_row.property : 0;
        } else {
            iron_event_ptr_row_t pointer_row;

            return IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(pointer, list_index), &pointer_row)) ? pointer_row.event : 0;
        }
    }
    return list_index;
}

iron_u32 iron_member_owner(iron_assembly_t *assembly, iron_member_list_kind_t kind, iron_u32 member_row)
{
    const member_list_tables_t *tables = &member_list_tables[kind];
    iron_u32 pointer_count = iron_metadata_table_rows(&assembly->metadata, tables->pointer);
    iron_u32 list_index = member_row;
    iron_u32 map_row;
    iron_u32 parent;
    iron_u32 list;

    /* With a Ptr table (uncompressed #- metadata) the lists index Ptr rows: find the one that names member_row. */
    if (pointer_count != 0) {
        for (list_index = 1; list_index <= pointer_count && iron_member_list_row(assembly, kind, list_index) != member_row; list_index++) {
        }
        if (list_index > pointer_count) {
            return 0;
        }
    }
    map_row = iron_metadata_list_owner(&assembly->metadata, tables->list, list_index);
    return map_row != 0 && read_map_row(assembly, kind, map_row, &parent, &list) ? parent : 0;
}

/* The nested types of each TypeDef in NestedClass row order, indexed once per assembly: the table is sorted by its
 * nested type (II.22.32), not by the enclosing one. nested_starts[t] .. nested_starts[t + 1] index nested_rows. */
static iron_bool build_nested_index(iron_assembly_t *assembly)
{
    iron_u32 type_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF);
    iron_u32 nested_count = iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_NESTED_CLASS);
    iron_u32 *starts;
    iron_u32 *rows;
    iron_u32 row;
    iron_u32 type_row;

    starts = (iron_u32 *)iron_alloc(assembly->allocator, ((iron_size)type_count + 2) * sizeof(iron_u32));
    rows = (iron_u32 *)iron_alloc(assembly->allocator, ((iron_size)nested_count + 1) * sizeof(iron_u32));
    if (!starts || !rows) {
        if (starts) {
            iron_free(assembly->allocator, starts, ((iron_size)type_count + 2) * sizeof(iron_u32));
        }
        if (rows) {
            iron_free(assembly->allocator, rows, ((iron_size)nested_count + 1) * sizeof(iron_u32));
        }
        return IRON_FALSE;
    }
    memset(starts, 0, ((iron_size)type_count + 2) * sizeof(iron_u32));
    for (row = 1; row <= nested_count; row++) {
        iron_nested_class_row_t nested;

        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, row), &nested)) &&
            nested.enclosing_class >= 1 && nested.enclosing_class <= type_count) {
            starts[nested.enclosing_class + 1]++;
        }
    }
    for (type_row = 1; type_row <= type_count; type_row++) {
        starts[type_row + 1] += starts[type_row];
    }
    for (row = 1; row <= nested_count; row++) {
        iron_nested_class_row_t nested;

        if (IRON_RESULT_OK(iron_metadata_read_row(&assembly->metadata, IRON_MAKE_TOKEN(IRON_TABLE_NESTED_CLASS, row), &nested)) &&
            nested.enclosing_class >= 1 && nested.enclosing_class <= type_count) {
            rows[starts[nested.enclosing_class]++] = nested.nested_class;
        }
    }
    /* The fill moved each start to the next type's; shift them back. */
    for (type_row = type_count + 1; type_row >= 2; type_row--) {
        starts[type_row] = starts[type_row - 1];
    }
    starts[1] = 0;
    assembly->nested_starts = starts;
    assembly->nested_rows = rows;
    return IRON_TRUE;
}

iron_bool iron_nested_type_rows(iron_assembly_t *assembly, iron_u32 enclosing_row, const iron_u32 **rows, iron_u32 *count)
{
    *rows = NULL;
    *count = 0;
    if (!assembly->nested_starts && !build_nested_index(assembly)) {
        return IRON_FALSE;
    }
    if (enclosing_row == 0 || enclosing_row > iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF)) {
        return IRON_TRUE;
    }
    *rows = assembly->nested_rows + assembly->nested_starts[enclosing_row];
    *count = assembly->nested_starts[enclosing_row + 1] - assembly->nested_starts[enclosing_row];
    return IRON_TRUE;
}
