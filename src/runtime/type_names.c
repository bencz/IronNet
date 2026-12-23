/*
 * IronNet CLR Interpreter
 * type_names.c - Type names as .NET writes them
 */

#include "loader.h"
#include "token_cache.h"
#include "iron/exec.h"
#include "iron/pe.h"
#include "iron/debug.h"
#include "iron/thread.h"
#include <string.h>
#include <stdio.h>

/* Nesting depth beyond which a type name is cut short (only reachable through a malformed or hostile image). */
#define IRON_TYPE_NAME_MAX_DEPTH 64u

static void append_type_name_at_depth(iron_string_builder_t *builder, const iron_runtime_type_t *type, iron_type_name_style_t style, iron_u32 depth)
{
    iron_u32 index;

    if (!type || depth >= IRON_TYPE_NAME_MAX_DEPTH) {
        return;
    }
    if (type->kind == IRON_KIND_ARRAY && type->element) {
        append_type_name_at_depth(builder, type->element, style, depth + 1);
        if (type->element_type == IRON_TYPE_SZARRAY) {
            iron_sb_append_cstr(builder, "[]");
        } else if (type->array_rank <= 1) {
            iron_sb_append_cstr(builder, "[*]");
        } else {
            iron_sb_append_char(builder, '[');
            for (index = 1; index < type->array_rank; index++) {
                iron_sb_append_char(builder, ',');
            }
            iron_sb_append_char(builder, ']');
        }
        return;
    }
    if ((type->kind == IRON_KIND_POINTER || type->kind == IRON_KIND_BYREF) && type->element) {
        append_type_name_at_depth(builder, type->element, style, depth + 1);
        iron_sb_append_char(builder, type->kind == IRON_KIND_POINTER ? '*' : '&');
        return;
    }
    if (type->is_generic_instance && type->generic_definition) {
        append_type_name_at_depth(builder, type->generic_definition, style, depth + 1);
        iron_sb_append_char(builder, '[');
        for (index = 0; index < type->generic_arg_count; index++) {
            if (index > 0) {
                iron_sb_append_char(builder, ',');
            }
            /* Only the outermost name takes the cast style: .NET writes List`1[Outer+Inner] in a cast message. */
            append_type_name_at_depth(builder, type->generic_args[index], IRON_TYPE_NAME_TO_STRING, depth + 1);
        }
        iron_sb_append_char(builder, ']');
        return;
    }
    if (type->declaring_type && type->kind != IRON_KIND_GENERIC_PARAM) {
        if (style == IRON_TYPE_NAME_TO_STRING) {
            append_type_name_at_depth(builder, type->declaring_type, style, depth + 1);
            iron_sb_append_char(builder, '+');
        }
    } else if (type->namespace_ && type->namespace_[0] && type->kind != IRON_KIND_GENERIC_PARAM) {
        iron_sb_append_cstr(builder, type->namespace_);
        iron_sb_append_char(builder, '.');
    }
    iron_sb_append_cstr(builder, type->name ? type->name : "");
}

void iron_type_append_name(iron_string_builder_t *builder, const iron_runtime_type_t *type, iron_type_name_style_t style)
{
    if (builder) {
        append_type_name_at_depth(builder, type, style, 0);
    }
}
