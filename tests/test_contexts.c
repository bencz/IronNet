/*
 * IronNet CLR Interpreter
 * test_contexts.c - Execution contexts created and destroyed in turn in one process
 *
 * Takes the corlib and examples/FinalizerTest.exe. Runs the program in a new domain and execution context twice: each
 * run starts the context's finalizer thread (docs/design/gc.md, section 8), whose finalizers must all have run when
 * the program returns from its last GC.WaitForPendingFinalizers, and iron_exec_destroy must stop and join that thread
 * before it frees the context, so the second context starts from a clean state.
 */

#include <stdio.h>
#include <string.h>
#include "iron/iron.h"

/* The finalizers FinalizerTest runs: one object of its first collection and the re-registered one of its third. */
#define FINALIZER_TEST_FINALIZED 2u

static int g_failures;

#define CHECK(condition, what) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAILED: %s (%s:%d)\n", (what), __FILE__, __LINE__); \
        g_failures++; \
    } \
} while (0)

/* Runs the program at path in a new domain and context and destroys both; the number of finalizers that ran. */
static iron_u32 run_once(const char *corlib_path, const char *path, iron_bool *ran)
{
    iron_domain_t *domain = NULL;
    iron_exec_context_t *ctx = NULL;
    iron_domain_config_t config;
    iron_assembly_t *corlib;
    iron_assembly_t *assembly;
    iron_runtime_method_t *entry_point;
    iron_stack_value_t result;
    iron_gc_stats_t stats;

    *ran = IRON_FALSE;
    memset(&stats, 0, sizeof(stats));
    memset(&config, 0, sizeof(config));
    config.name = "contexts";
    config.base_path = ".";
    if (IRON_RESULT_OK(iron_domain_create(&domain, &config, NULL)) &&
        IRON_RESULT_OK(iron_exec_create(&ctx, domain, NULL)) &&
        IRON_RESULT_OK(iron_register_corlib(ctx)) &&
        IRON_RESULT_OK(iron_domain_load_assembly(domain, corlib_path, &corlib)) &&
        IRON_RESULT_OK(iron_domain_load_assembly(domain, path, &assembly)) &&
        (entry_point = iron_assembly_get_entry_point(assembly)) != NULL) {
        memset(&result, 0, sizeof(result));
        *ran = IRON_RESULT_OK(iron_exec_method(ctx, entry_point, NULL, 0, &result));
        iron_gc_get_stats(&ctx->gc, &stats);
    }
    if (ctx) {
        iron_exec_destroy(ctx);
    }
    if (domain) {
        iron_domain_destroy(domain);
    }
    return stats.finalized_count;
}

int main(int argc, char **argv)
{
    iron_u32 run;

    if (argc != 3) {
        fprintf(stderr, "usage: %s <corlib> <FinalizerTest.exe>\n", argv[0]);
        return 2;
    }
    if (!IRON_RESULT_OK(iron_init())) {
        fprintf(stderr, "cannot initialize the runtime\n");
        return 2;
    }
    for (run = 0; run < 2; run++) {
        iron_bool ran;
        iron_u32 finalized = run_once(argv[1], argv[2], &ran);

        CHECK(ran, "the program runs");
        CHECK(finalized == FINALIZER_TEST_FINALIZED, "every finalizer ran on the finalizer thread");
    }
    iron_shutdown();
    if (g_failures) {
        fprintf(stderr, "%d check(s) failed\n", g_failures);
        return 1;
    }
    printf("contexts: all checks passed\n");
    return 0;
}
