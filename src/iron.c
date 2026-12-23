/*
 * IronNet CLR Interpreter
 * iron.c - Runtime initialization and the host startup sequence shared by the embedding API and the ironnet host
 */

#include "iron/iron.h"
#include "iron/corlib.h"
#include <string.h>

iron_result_t iron_init(void)
{
    return IRON_SUCCESS;
}

void iron_shutdown(void)
{
}

const char *iron_version(void)
{
    return IRON_VERSION_STRING;
}

iron_result_t iron_host_start(iron_host_t *host, const iron_host_config_t *config)
{
    iron_domain_config_t domain_config;
    iron_result_t result;

    if (!host || !config || !config->corlib_path) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "The host needs a configuration with the corlib path");
    }
    memset(host, 0, sizeof(*host));

    memset(&domain_config, 0, sizeof(domain_config));
    domain_config.name = "IronNet";
    domain_config.base_path = config->base_path ? config->base_path : ".";
    domain_config.assembly_paths = config->search_paths;
    domain_config.assembly_path_count = config->search_path_count;
    result = iron_domain_create(&host->domain, &domain_config, config->allocator);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }

    result = iron_exec_create(&host->ctx, host->domain, config->exec_config);
    if (IRON_RESULT_OK(result)) {
        result = iron_register_corlib(host->ctx);
    }
    /* The corlib is the first assembly of the domain (domain->corlib). */
    if (IRON_RESULT_OK(result)) {
        result = iron_domain_load_assembly(host->domain, config->corlib_path, &host->corlib);
    }
    if (!IRON_RESULT_OK(result)) {
        iron_host_stop(host);
    }
    return result;
}

iron_result_t iron_host_run(iron_host_t *host, iron_assembly_t *assembly, int argc, const char **argv, int *exit_code)
{
    iron_runtime_method_t *entry_point;
    iron_result_t result;

    if (!host || !host->ctx || !assembly || !exit_code) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    *exit_code = 0;
    entry_point = iron_assembly_get_entry_point(assembly);
    if (!entry_point) {
        return IRON_ERROR(IRON_ERR_METHOD_NOT_FOUND, "The assembly has no entry point");
    }
    result = iron_exec_entry_point(host->ctx, entry_point, argv, argc, exit_code);
    /* When Main returns, .NET waits for the foreground threads and for the finalizer that is running, and runs none of
     * the queued finalizers (examples/FinalizerAtExitTest.cs). An unhandled exception never gets here: it ends the
     * process at once in iron_exec_fail_unhandled, as on .NET (examples/fatal/FinalizerAtFailedExitTest.cs). A runtime
     * error stops the finalizer thread the same way before the context goes. */
    if (IRON_RESULT_OK(result)) {
        host->abandon = iron_exec_wait_foreground_threads(host->ctx);
    }
    iron_gc_finalizer_stop(&host->ctx->gc);
    return result;
}

void iron_host_stop(iron_host_t *host)
{
    if (!host) {
        return;
    }
    if (host->abandon) {
        iron_exec_abandon(host->ctx);
    } else {
        if (host->ctx) {
            iron_exec_destroy(host->ctx);
        }
        if (host->domain) {
            iron_domain_destroy(host->domain);
        }
    }
    memset(host, 0, sizeof(*host));
}

/* Starts a host, loads the program from path (or from the image in data), runs it and stops the host. */
static iron_result_t run_program(const iron_host_config_t *config, const char *path, const iron_u8 *data, iron_size size, int argc, const char **argv,
                                 int *exit_code)
{
    iron_host_t host;
    iron_assembly_t *assembly;
    iron_result_t result;

    if (!exit_code) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    *exit_code = 0;
    result = iron_host_start(&host, config);
    if (!IRON_RESULT_OK(result)) {
        return result;
    }
    result = path ? iron_domain_load_assembly(host.domain, path, &assembly) : iron_domain_load_assembly_memory(host.domain, data, size, &assembly);
    if (IRON_RESULT_OK(result)) {
        result = iron_host_run(&host, assembly, argc, argv, exit_code);
    }
    iron_host_stop(&host);
    return result;
}

iron_result_t iron_run_assembly(const iron_host_config_t *config, const char *path, int argc, const char **argv, int *exit_code)
{
    if (!path) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    return run_program(config, path, NULL, 0, argc, argv, exit_code);
}

iron_result_t iron_run_assembly_memory(const iron_host_config_t *config, const iron_u8 *data, iron_size size, int argc, const char **argv, int *exit_code)
{
    if (!data || size == 0) {
        return IRON_ERROR(IRON_ERR_NULL_POINTER, "Invalid parameters");
    }
    return run_program(config, NULL, data, size, argc, argv, exit_code);
}
