/*
 * IronNet CLR Interpreter
 * test_ir_check.c - The IronIR front end over every method body of the corlib and of the example programs
 *
 * Usage: test_ir_check <corlib> [<assembly>...]. Loads each assembly beside the corlib in a domain of its own and runs
 * iron_ir_check_method on every method of it that has an IL body and is not a generic definition (the corlib's
 * methods are checked once, in the first domain). Every method the check rejects is printed with the reason; the
 * test fails when any is rejected (docs/design/ironir.md, migration step 1: the list must be clear before the
 * translator enforces its findings). It also checks hand-written bodies against the rules of section 6.4, and
 * mutated copies of short corlib bodies, which must be judged without reading outside them. Every accepted body is
 * also translated to IronIR (mutated ones included), and the methods left to the old interpreter are counted by reason.
 */

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "iron/iron.h"

static unsigned g_checked;
static unsigned g_rejected;
static unsigned g_translated;
static unsigned g_untranslated_ir_tests;

/* Why the translator left methods to the old interpreter, with counts (migration step 2 translates a subset). */
#define MAX_REASONS 64
static struct { const char *reason; unsigned count; } g_reasons[MAX_REASONS];

static void count_reason(const char *reason)
{
    unsigned index;

    for (index = 0; index < MAX_REASONS && g_reasons[index].reason; index++) {
        if (strcmp(g_reasons[index].reason, reason) == 0) {
            g_reasons[index].count++;
            return;
        }
    }
    if (index < MAX_REASONS) {
        g_reasons[index].reason = reason;
        g_reasons[index].count = 1;
    }
}

static const char *status_name(iron_ir_check_status_t status)
{
    switch (status) {
        case IRON_IR_CHECK_OK: return "ok";
        case IRON_IR_CHECK_INVALID: return "invalid";
        case IRON_IR_CHECK_UNRESOLVED: return "unresolved";
        default: return "out of memory";
    }
}

/* Methods whose finding is the point of their example: they use a type the loader refuses (an expanding generic
 * instance, II.9.2), so their tokens do not resolve, as on .NET. */
static const struct {
    const char *assembly;
    const char *method;
    iron_ir_check_status_t status;
} g_expected_findings[] = {
    { "ExpandingGenericTest", "UseExpand", IRON_IR_CHECK_UNRESOLVED },
    { "ExpandingGenericTest", "UseGrow", IRON_IR_CHECK_UNRESOLVED },
};

static iron_bool expected_finding(const iron_assembly_t *assembly, const iron_runtime_method_t *method, iron_ir_check_status_t status)
{
    iron_size index;

    for (index = 0; index < sizeof(g_expected_findings) / sizeof(g_expected_findings[0]); index++) {
        if (assembly->name && method->name && strcmp(assembly->name, g_expected_findings[index].assembly) == 0 &&
            strcmp(method->name, g_expected_findings[index].method) == 0 && status == g_expected_findings[index].status) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

static iron_bool is_generic_definition(const iron_runtime_method_t *method)
{
    const iron_runtime_type_t *type;

    if (method->is_generic_definition || method->generic_param_count != 0) {
        return IRON_TRUE;
    }
    for (type = method->declaring_type; type; type = type->declaring_type) {
        if (type->is_generic_definition || type->generic_param_count != 0) {
            return IRON_TRUE;
        }
    }
    return IRON_FALSE;
}

static void check_assembly(iron_exec_context_t *ctx, iron_assembly_t *assembly)
{
    iron_thread_context_t *thread = iron_exec_get_current_thread(ctx);
    iron_u32 index;
    iron_bool acquired;

    /* Types load lazily; loading each TypeDef gives its methods their declaring type. */
    acquired = iron_exec_enter_execution(ctx);
    for (index = 1; index <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_TYPE_DEF); index++) {
        (void)iron_type_resolve_token(assembly->module, IRON_MAKE_TOKEN(IRON_TABLE_TYPE_DEF, index));
    }
    iron_exec_leave_execution(ctx, acquired);
    for (index = 1; index <= iron_metadata_table_rows(&assembly->metadata, IRON_TABLE_METHOD_DEF); index++) {
        iron_runtime_method_t *method = iron_resolve_method_token(assembly, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, index));
        iron_ir_check_result_t result;

        if (!method || !method->declaring_type || method->is_internal_call || (method->attrs & IRON_METHOD_ABSTRACT) != 0 ||
            (method->impl_attrs & IRON_IMPL_CODE_TYPE_MASK) != IRON_IMPL_IL || is_generic_definition(method) ||
            !IRON_RESULT_OK(iron_method_load_body(method)) || !method->body) {
            continue;
        }
        acquired = iron_exec_enter_execution(ctx);
        result = iron_ir_check_method(thread, method);
        if (result.status == IRON_IR_CHECK_OK) {
            const char *reason = NULL;

            if (iron_ir_try_translate(thread, method, &reason)) {
                g_translated++;
            } else {
                count_reason(reason ? reason : "(no reason)");
                /* The Ir* examples test IronIR: every method but Main, the constructors and those named Old* must run on it. */
                if (assembly->name && strncmp(assembly->name, "Ir", 2) == 0 && method->name && strcmp(method->name, "Main") != 0 &&
                    strcmp(method->name, ".ctor") != 0 && strcmp(method->name, ".cctor") != 0 && strncmp(method->name, "Old", 3) != 0) {
                    printf("%s: %s not translated: %s\n", assembly->name, method->name, reason ? reason : "");
                    g_untranslated_ir_tests++;
                }
            }
        }
        iron_exec_leave_execution(ctx, acquired);
        g_checked++;
        if (result.status != IRON_IR_CHECK_OK && !expected_finding(assembly, method, result.status)) {
            g_rejected++;
            printf("%s: %s::%s IL_%04X %s: %s", assembly->name ? assembly->name : "?",
                   method->declaring_type->full_name ? method->declaring_type->full_name : method->declaring_type->name,
                   method->name ? method->name : "?", result.il_offset, status_name(result.status),
                   result.reason ? result.reason : "");
            if (result.status == IRON_IR_CHECK_UNRESOLVED) {
                printf(" (token 0x%08X)", result.token);
            }
            printf("\n");
        }
    }
}

/* A static method of the corlib taking and returning int32, without locals: its body is replaced by each body of the
 * rule tests below. */
static iron_runtime_method_t *find_int_function(iron_assembly_t *corlib)
{
    iron_u32 index;

    for (index = 1; index <= iron_metadata_table_rows(&corlib->metadata, IRON_TABLE_METHOD_DEF); index++) {
        iron_runtime_method_t *method = iron_resolve_method_token(corlib, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, index));

        if (method && method->declaring_type && (method->attrs & IRON_METHOD_STATIC) != 0 && !is_generic_definition(method) &&
            !method->is_internal_call && IRON_RESULT_OK(iron_method_load_signature(method)) && method->param_count == 1 &&
            method->params && method->params[0] && iron_type_is_well_known(method->params[0]->param_type, IRON_WELL_KNOWN_INT32) &&
            iron_type_is_well_known(method->return_type, IRON_WELL_KNOWN_INT32) && IRON_RESULT_OK(iron_method_load_body(method)) &&
            method->body && method->body->local_var_sig_token == 0) {
            return method;
        }
    }
    return NULL;
}

typedef struct rule_case {
    const char *name;
    iron_u8 code[16];
    iron_u32 size;
    iron_u16 max_stack;
    iron_u32 clause_flags;       /* UINT32_MAX: no clause */
    iron_u32 try_offset, try_length, handler_offset, handler_length;
    iron_ir_check_status_t expected;
} rule_case_t;

#define NO_CLAUSE UINT32_MAX, 0, 0, 0, 0

/* Bodies for an int32 (int32) method; each must be accepted or rejected as ECMA-335 says (docs/design/ironir.md 6.4).
 * The call instructions call the method itself; a filter clause's filter starts right after its try block. */
static const rule_case_t g_rule_cases[] = {
    { "ldarg.0; ret", { 0x02, 0x2A }, 2, 1, NO_CLAUSE, IRON_IR_CHECK_OK },
    { "stack underflow", { 0x58, 0x2A }, 2, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "ret with two values", { 0x02, 0x02, 0x2A }, 3, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "falls off the end", { 0x02 }, 1, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "truncated ldc.i4", { 0x20, 0x01, 0x00 }, 3, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "branch into an instruction", { 0x2B, 0x01, 0x20, 0x00, 0x00, 0x00, 0x00, 0x2A }, 8, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "int32 + int64", { 0x02, 0x16, 0x6A, 0x58, 0x2A }, 5, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "depths differ at a join", { 0x02, 0x2C, 0x01, 0x02, 0x02, 0x2A }, 6, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "backward branch with a stack to a block after br (III.1.7.5)", { 0x2B, 0x01, 0x2A, 0x02, 0x2B, 0xFC }, 6, 1, NO_CLAUSE,
      IRON_IR_CHECK_INVALID },
    { "volatile. add", { 0x02, 0x02, 0xFE, 0x13, 0x58, 0x2A }, 6, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "unaligned. 3", { 0x0F, 0x00, 0xFE, 0x12, 0x03, 0x4A, 0x2A }, 7, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "unaligned. 1 ldind.i4 through ldarga", { 0x0F, 0x00, 0xFE, 0x12, 0x01, 0x4A, 0x2A }, 7, 1, NO_CLAUSE, IRON_IR_CHECK_OK },
    { "localloc with another value on the stack", { 0x02, 0x02, 0xFE, 0x0F, 0x26, 0x2A }, 6, 2, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "byref arithmetic (unverifiable, valid)", { 0x0F, 0x00, 0x16, 0x58, 0x4A, 0x2A }, 6, 2, NO_CLAUSE, IRON_IR_CHECK_OK },
    { "max_stack exceeded", { 0x02, 0x02, 0x58, 0x2A }, 4, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "endfinally outside a handler", { 0xDC, 0x02, 0x2A }, 3, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "rethrow outside a catch", { 0xFE, 0x1A, 0x02, 0x2A }, 4, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "undefined opcode", { 0x24, 0x02, 0x2A }, 3, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "unreachable code after throw is not typed", { 0x14, 0x7A, 0x58, 0x2A }, 4, 1, NO_CLAUSE, IRON_IR_CHECK_OK },
    { "tail. call not followed by ret", { 0x02, 0xFE, 0x14, 0x28, 0, 0, 0, 0, 0x26, 0x02, 0x2A }, 11, 1, NO_CLAUSE,
      IRON_IR_CHECK_INVALID },
    { "tail. call followed by ret", { 0x02, 0xFE, 0x14, 0x28, 0, 0, 0, 0, 0x2A }, 9, 1, NO_CLAUSE, IRON_IR_CHECK_OK },
    { "try/finally with leave", { 0x02, 0x26, 0xDE, 0x01, 0xDC, 0x02, 0x2A }, 7, 1, IRON_EX_CLAUSE_FINALLY, 0, 4, 4, 1,
      IRON_IR_CHECK_OK },
    { "ret inside a try block", { 0x02, 0x2A, 0xDC }, 3, 1, IRON_EX_CLAUSE_FINALLY, 0, 2, 2, 1, IRON_IR_CHECK_INVALID },
    { "leave out of a finally handler", { 0x02, 0x26, 0xDE, 0x03, 0xDE, 0x01, 0xDC, 0x02, 0x2A }, 9, 1, IRON_EX_CLAUSE_FINALLY,
      0, 4, 4, 3, IRON_IR_CHECK_INVALID },
    { "fall-through into a handler", { 0x02, 0x26, 0x00, 0xDC, 0x02, 0x2A }, 6, 1, IRON_EX_CLAUSE_FINALLY, 0, 3, 3, 1,
      IRON_IR_CHECK_INVALID },
    { "non-empty stack falling into a protected block (I.12.4.2.8.1)", { 0x02, 0x00, 0xDE, 0x00, 0xDC, 0x2A }, 6, 1,
      IRON_EX_CLAUSE_FINALLY, 1, 3, 4, 1, IRON_IR_CHECK_INVALID },
    { "non-empty stack branching to a protected block", { 0x02, 0x2B, 0x00, 0x00, 0xDE, 0x00, 0xDC, 0x2A }, 8, 1,
      IRON_EX_CLAUSE_FINALLY, 3, 3, 6, 1, IRON_IR_CHECK_INVALID },
    { "filter ending in endfilter", { 0x00, 0xDE, 0x07, 0x26, 0x17, 0xFE, 0x11, 0x26, 0xDE, 0x00, 0x02, 0x2A }, 12, 1,
      IRON_EX_CLAUSE_FILTER, 0, 3, 7, 3, IRON_IR_CHECK_OK },
    { "filter not ending in endfilter", { 0x00, 0xDE, 0x06, 0x26, 0x2B, 0xFE, 0x26, 0xDE, 0x00, 0x02, 0x2A }, 11, 1,
      IRON_EX_CLAUSE_FILTER, 0, 3, 6, 3, IRON_IR_CHECK_INVALID },
    { "callvirt of a static method", { 0x02, 0x6F, 0, 0, 0, 0, 0x2A }, 7, 1, NO_CLAUSE, IRON_IR_CHECK_INVALID },
    { "readonly. call of a method that is not an array's Address", { 0x02, 0xFE, 0x1E, 0x28, 0, 0, 0, 0, 0x2A }, 9, 1, NO_CLAUSE,
      IRON_IR_CHECK_INVALID },
};

static unsigned g_rule_failures;

static void run_rule_cases(iron_exec_context_t *ctx, iron_assembly_t *corlib)
{
    iron_thread_context_t *thread = iron_exec_get_current_thread(ctx);
    iron_runtime_method_t *method = find_int_function(corlib);
    iron_method_body_t *original;
    iron_size index;

    if (!method) {
        printf("rule tests: no static int32 (int32) method without locals in the corlib\n");
        g_rule_failures++;
        return;
    }
    original = method->body;
    for (index = 0; index < sizeof(g_rule_cases) / sizeof(g_rule_cases[0]); index++) {
        const rule_case_t *rule = &g_rule_cases[index];
        iron_u8 code[sizeof(rule->code)];
        iron_method_body_t body;
        iron_exception_clause_t clause;
        iron_ir_check_result_t result;
        iron_bool acquired;

        memset(&body, 0, sizeof(body));
        memcpy(code, rule->code, sizeof(code));
        if ((code[3] == 0x28 && code[1] == 0xFE) || code[1] == 0x6F) {
            iron_u32 at = code[1] == 0x6F ? 2u : 4u;

            code[at] = (iron_u8)(method->token & 0xFFu);
            code[at + 1] = (iron_u8)((method->token >> 8) & 0xFFu);
            code[at + 2] = (iron_u8)((method->token >> 16) & 0xFFu);
            code[at + 3] = (iron_u8)((method->token >> 24) & 0xFFu);
        }
        body.code = code;
        body.code_size = rule->size;
        body.max_stack = rule->max_stack;
        if (rule->clause_flags != UINT32_MAX) {
            memset(&clause, 0, sizeof(clause));
            clause.flags = rule->clause_flags;
            clause.try_offset = rule->try_offset;
            clause.try_length = rule->try_length;
            clause.handler_offset = rule->handler_offset;
            clause.handler_length = rule->handler_length;
            if (rule->clause_flags == IRON_EX_CLAUSE_FILTER) {
                clause.u.filter_offset = rule->try_offset + rule->try_length;
            }
            body.exceptions = &clause;
            body.exception_count = 1;
        }
        method->body = &body;
        acquired = iron_exec_enter_execution(ctx);
        result = iron_ir_check_method(thread, method);
        iron_exec_leave_execution(ctx, acquired);
        method->body = original;
        if (result.status != rule->expected) {
            printf("rule test \"%s\": expected %s, got %s at IL_%04X (%s)\n", rule->name, status_name(rule->expected),
                   status_name(result.status), result.il_offset, result.reason ? result.reason : "");
            g_rule_failures++;
        }
    }
}

/* Bodies whose size once made the check use memory or time far beyond their size: blocks entered with a deep
 * max_stack, and deeply nested finally clauses. Each must be judged, quickly (the CTest timeout bounds it). */
static void run_large_cases(iron_exec_context_t *ctx, iron_assembly_t *corlib)
{
    enum { BRANCHES = 1000, LEVELS = 2000 };
    iron_thread_context_t *thread = iron_exec_get_current_thread(ctx);
    iron_runtime_method_t *method = find_int_function(corlib);
    iron_method_body_t *original;
    iron_method_body_t body;
    iron_exception_clause_t *clauses;
    iron_u8 *code;
    iron_u32 index;
    iron_u32 handlers;
    iron_ir_check_result_t result;
    iron_bool acquired;

    code = (iron_u8 *)malloc(2u * LEVELS + 7u);
    clauses = (iron_exception_clause_t *)calloc(LEVELS, sizeof(*clauses));
    if (!method || !code || !clauses) {
        printf("large tests: cannot prepare\n");
        g_rule_failures++;
        free(code);
        free(clauses);
        return;
    }
    original = method->body;

    /* br.s to itself, BRANCHES times, then ldarg.0; ret; max_stack 65535. */
    for (index = 0; index < BRANCHES; index++) {
        code[2 * index] = 0x2B;
        code[2 * index + 1] = 0xFE;
    }
    code[2 * BRANCHES] = 0x02;
    code[2 * BRANCHES + 1] = 0x2A;
    memset(&body, 0, sizeof(body));
    body.code = code;
    body.code_size = 2u * BRANCHES + 2u;
    body.max_stack = 65535;
    method->body = &body;
    acquired = iron_exec_enter_execution(ctx);
    result = iron_ir_check_method(thread, method);
    iron_exec_leave_execution(ctx, acquired);
    method->body = original;
    if (result.status != IRON_IR_CHECK_OK) {
        printf("large test \"branches to themselves\": %s (%s)\n", status_name(result.status), result.reason ? result.reason : "");
        g_rule_failures++;
    }

    /* LEVELS nested try blocks starting with one nop each, a leave out of all of them, then their finally handlers,
     * innermost first, each one endfinally, then ldarg.0; ret. */
    handlers = LEVELS + 5u;
    for (index = 0; index < LEVELS; index++) {
        iron_exception_clause_t *clause = &clauses[LEVELS - 1u - index];  /* innermost first (I.12.4.2.5) */

        code[index] = 0x00;
        clause->flags = IRON_EX_CLAUSE_FINALLY;
        clause->try_offset = index;
        clause->handler_offset = handlers + (LEVELS - 1u - index);
        clause->try_length = clause->handler_offset - index;
        clause->handler_length = 1;
        code[clause->handler_offset] = 0xDC;
    }
    code[LEVELS] = 0xDD;
    code[LEVELS + 1] = (iron_u8)(LEVELS & 0xFFu);
    code[LEVELS + 2] = (iron_u8)((LEVELS >> 8) & 0xFFu);
    code[LEVELS + 3] = 0;
    code[LEVELS + 4] = 0;
    code[handlers + LEVELS] = 0x02;
    code[handlers + LEVELS + 1] = 0x2A;
    memset(&body, 0, sizeof(body));
    body.code = code;
    body.code_size = handlers + LEVELS + 2u;
    body.max_stack = 1;
    body.exceptions = clauses;
    body.exception_count = LEVELS;
    method->body = &body;
    acquired = iron_exec_enter_execution(ctx);
    result = iron_ir_check_method(thread, method);
    iron_exec_leave_execution(ctx, acquired);
    method->body = original;
    if (result.status != IRON_IR_CHECK_OK) {
        printf("large test \"nested finally\": %s at IL_%04X (%s)\n", status_name(result.status), result.il_offset,
               result.reason ? result.reason : "");
        g_rule_failures++;
    }
    free(code);
    free(clauses);
}

/* Every byte of every short corlib method body changed in turn: the check must reject or accept each copy without
 * reading outside it (the asan preset makes an out-of-bounds read a failure). */
static void mutate_bodies(iron_exec_context_t *ctx, iron_assembly_t *corlib)
{
    static const iron_u8 values[] = { 0x00, 0xFE, 0xFF, 0x2A, 0x45, 0x80 };
    iron_thread_context_t *thread = iron_exec_get_current_thread(ctx);
    iron_u32 index;
    unsigned copies = 0;

    for (index = 1; index <= iron_metadata_table_rows(&corlib->metadata, IRON_TABLE_METHOD_DEF); index += 5) {
        iron_runtime_method_t *method = iron_resolve_method_token(corlib, IRON_MAKE_TOKEN(IRON_TABLE_METHOD_DEF, index));
        iron_method_body_t *original;
        iron_method_body_t body;
        iron_u8 *code;
        iron_u32 position;
        iron_size value;

        if (!method || !method->declaring_type || method->is_internal_call || is_generic_definition(method) ||
            !IRON_RESULT_OK(iron_method_load_body(method)) || !method->body || method->body->code_size > 48) {
            continue;
        }
        original = method->body;
        code = (iron_u8 *)malloc(original->code_size);
        if (!code) {
            continue;
        }
        body = *original;
        body.code = code;
        for (position = 0; position < original->code_size; position++) {
            for (value = 0; value < sizeof(values); value++) {
                iron_bool acquired;

                memcpy(code, original->code, original->code_size);
                code[position] = values[value];
                method->body = &body;
                acquired = iron_exec_enter_execution(ctx);
                if (iron_ir_check_method(thread, method).status == IRON_IR_CHECK_OK) {
                    const char *reason = NULL;

                    (void)iron_ir_try_translate(thread, method, &reason);
                }
                iron_exec_leave_execution(ctx, acquired);
                method->body = original;
                copies++;
            }
        }
        free(code);
    }
    printf("%u mutated bodies checked\n", copies);
}

static int check_in_domain(const char *corlib_path, const char *path, iron_bool check_corlib)
{
    iron_domain_t *domain = NULL;
    iron_exec_context_t *ctx = NULL;
    iron_exec_config_t exec_config = IRON_EXEC_DEFAULT_CONFIG;
    iron_domain_config_t config;
    iron_assembly_t *corlib = NULL;
    iron_assembly_t *assembly = NULL;
    int status = 0;

    memset(&config, 0, sizeof(config));
    config.name = "ir-check";
    config.base_path = ".";
    if (!IRON_RESULT_OK(iron_domain_create(&domain, &config, NULL)) || !IRON_RESULT_OK(iron_exec_create(&ctx, domain, &exec_config)) ||
        !IRON_RESULT_OK(iron_register_corlib(ctx)) || !IRON_RESULT_OK(iron_domain_load_assembly(domain, corlib_path, &corlib)) ||
        (path && !IRON_RESULT_OK(iron_domain_load_assembly(domain, path, &assembly)))) {
        fprintf(stderr, "cannot load %s\n", path ? path : corlib_path);
        status = 2;
    } else {
        if (check_corlib) {
            check_assembly(ctx, corlib);
            run_rule_cases(ctx, corlib);
            run_large_cases(ctx, corlib);
            mutate_bodies(ctx, corlib);
        }
        if (assembly) {
            check_assembly(ctx, assembly);
        }
    }
    if (ctx) {
        iron_exec_destroy(ctx);
    }
    if (domain) {
        iron_domain_destroy(domain);
    }
    return status;
}

int main(int argc, char **argv)
{
    int index;

    if (argc < 2) {
        fprintf(stderr, "usage: %s <corlib> [<assembly>...]\n", argv[0]);
        return 2;
    }
    if (!IRON_RESULT_OK(iron_init())) {
        fprintf(stderr, "cannot initialize the runtime\n");
        return 2;
    }
    if (check_in_domain(argv[1], NULL, IRON_TRUE) != 0) {
        return 2;
    }
    for (index = 2; index < argc; index++) {
        if (check_in_domain(argv[1], argv[index], IRON_FALSE) != 0) {
            return 2;
        }
    }
    for (index = 0; index < MAX_REASONS && g_reasons[index].reason; index++) {
        printf("not translated: %u %s\n", g_reasons[index].count, g_reasons[index].reason);
    }
    printf("%u methods checked, %u rejected, %u translated to IronIR, %u rule tests failed\n", g_checked, g_rejected, g_translated,
           g_rule_failures);
    return g_rejected == 0 && g_rule_failures == 0 && g_untranslated_ir_tests == 0 ? 0 : 1;
}
