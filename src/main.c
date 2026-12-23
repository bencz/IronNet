/*
 * IronNet CLR Interpreter
 * main.c - Command-line interface
 * 
 * Usage: ironnet [options] <assembly.exe> [args...]
 */

#include "iron/iron.h"
#include "iron/corlib.h"
#include "iron/disasm.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================================
 * Version and Help
 * ============================================================================ */

#define IRONNET_VERSION_MAJOR 0
#define IRONNET_VERSION_MINOR 1
#define IRONNET_VERSION_PATCH 0

static void print_version(void)
{
    printf("IronNet CLI Interpreter v%d.%d.%d\n",
           IRONNET_VERSION_MAJOR, IRONNET_VERSION_MINOR, IRONNET_VERSION_PATCH);
    printf("C11 implementation of the ECMA-335 CLI\n");
}

static void print_usage(const char *program)
{
    printf("Usage: %s [options] <assembly.exe> [args...]\n\n", program);
    printf("Options:\n");
    printf("  -h, --help              Show this help message\n");
    printf("  -v, --version           Show version information\n");
    printf("  -L <path>               Add assembly search path\n");
    printf("  --corlib <path>         Path to corlib.dll (default: ./corlib/corlib.dll)\n");
    printf("  --debug                 Enable debug output (level: INFO)\n");
    printf("  --debug-level <level>   Set debug level (trace,debug,info,warn,error,fatal)\n");
    printf("  --debug-components <c>  Enable specific components (comma-separated)\n");
    printf("                          Components: core,gc,exec,metadata,pe,thread,corlib,all\n");
    printf("  --no-color              Disable colored output\n");
    printf("  --trace                 Trace IL execution (shortcut for --debug-level trace)\n");
    printf("  --disasm                Print the IL of the entry point before running it\n");
    printf("  --gc-threshold <n>      Collect when the managed heap reaches n bytes\n");
    printf("  --gc-stress             Collect before every allocation (finds unrooted references)\n");
    printf("  --engine <old|ir>       Interpreter: ir (default) runs methods on IronIR where it can, old never does\n");
    printf("  --verify-internal-calls Check the corlib's InternalCall methods against the native table, then exit\n");
    printf("\n");
    printf("Examples:\n");
    printf("  %s HelloWorld.exe\n", program);
    printf("  %s -L ./libs MyApp.exe arg1 arg2\n", program);
    printf("  %s --debug Program.exe\n", program);
    printf("  %s --debug-level trace --debug-components exec,gc Program.exe\n", program);
}

/* ============================================================================
 * Configuration
 * ============================================================================ */

typedef struct ironnet_config {
    const char *assembly_path;
    const char *corlib_path;
    const char **search_paths;
    int search_path_count;
    int search_path_capacity;
    const char **assembly_args;
    int assembly_argc;
    iron_bool debug_mode;
    iron_bool trace_mode;
    iron_bool disasm_mode;
    iron_log_level_t debug_level;
    iron_u32 debug_components;
    iron_bool no_color;
    iron_bool verify_internal_calls;
    iron_bool gc_threshold_set;
    iron_exec_engine_t engine;
    iron_size gc_threshold;
} ironnet_config_t;

static void config_init(ironnet_config_t *config)
{
    memset(config, 0, sizeof(*config));
    config->corlib_path = "corlib/corlib.dll";
    config->debug_level = IRON_LOG_INFO;
    config->debug_components = IRON_LOG_COMP_ALL;
}

static void config_add_search_path(ironnet_config_t *config, const char *path)
{
    if (config->search_path_count >= config->search_path_capacity) {
        int new_cap = config->search_path_capacity == 0 ? 4 : config->search_path_capacity * 2;
        const char **new_paths = (const char **)realloc(
            (void *)config->search_paths, 
            new_cap * sizeof(const char *));
        if (!new_paths) return;
        config->search_paths = new_paths;
        config->search_path_capacity = new_cap;
    }
    config->search_paths[config->search_path_count++] = path;
}

static void config_cleanup(ironnet_config_t *config)
{
    if (config->search_paths) {
        free((void *)config->search_paths);
    }
}

/* ============================================================================
 * Argument Parsing
 * ============================================================================ */

static int parse_args(int argc, char **argv, ironnet_config_t *config)
{
    int i;
    
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return -1;
        }
        else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            print_version();
            return -1;
        }
        else if (strcmp(argv[i], "-L") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: -L requires a path argument\n");
                return 1;
            }
            config_add_search_path(config, argv[++i]);
        }
        else if (strcmp(argv[i], "--corlib") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --corlib requires a path argument\n");
                return 1;
            }
            config->corlib_path = argv[++i];
        }
        else if (strcmp(argv[i], "--debug") == 0) {
            config->debug_mode = IRON_TRUE;
        }
        else if (strcmp(argv[i], "--debug-level") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --debug-level requires a level argument\n");
                return 1;
            }
            config->debug_mode = IRON_TRUE;
            config->debug_level = iron_debug_parse_level(argv[++i]);
        }
        else if (strcmp(argv[i], "--debug-components") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --debug-components requires a component list\n");
                return 1;
            }
            config->debug_mode = IRON_TRUE;
            config->debug_components = iron_debug_parse_components(argv[++i]);
        }
        else if (strcmp(argv[i], "--no-color") == 0) {
            config->no_color = IRON_TRUE;
        }
        else if (strcmp(argv[i], "--trace") == 0) {
            config->debug_mode = IRON_TRUE;
            config->trace_mode = IRON_TRUE;
            config->debug_level = IRON_LOG_TRACE;
        }
        else if (strcmp(argv[i], "--disasm") == 0) {
            config->disasm_mode = IRON_TRUE;
        }
        else if (strcmp(argv[i], "--gc-threshold") == 0) {
            char *end;
            unsigned long long threshold;

            if (i + 1 >= argc) {
                fprintf(stderr, "Error: --gc-threshold requires a number\n");
                return 1;
            }
            errno = 0;
            threshold = strtoull(argv[++i], &end, 10);
            if (argv[i][0] < '0' || argv[i][0] > '9' || errno != 0 || *end != '\0' || threshold > (unsigned long long)SIZE_MAX) {
                fprintf(stderr, "Error: --gc-threshold requires a byte count\n");
                return 1;
            }
            config->gc_threshold = (iron_size)threshold;
            config->gc_threshold_set = IRON_TRUE;
        }
        else if (strcmp(argv[i], "--verify-internal-calls") == 0) {
            config->verify_internal_calls = IRON_TRUE;
        }
        else if (strcmp(argv[i], "--engine") == 0 && i + 1 < argc &&
                 (strcmp(argv[i + 1], "old") == 0 || strcmp(argv[i + 1], "ir") == 0)) {
            config->engine = strcmp(argv[++i], "old") == 0 ? IRON_EXEC_ENGINE_OLD : IRON_EXEC_ENGINE_IR;
        }
        else if (strcmp(argv[i], "--gc-stress") == 0) {
            config->gc_threshold = 0;
            config->gc_threshold_set = IRON_TRUE;
        }
        else if (argv[i][0] == '-') {
            fprintf(stderr, "Error: Unknown option '%s'\n", argv[i]);
            return 1;
        }
        else {
            /* First non-option is the assembly */
            config->assembly_path = argv[i];
            /* Rest are arguments to the assembly */
            config->assembly_args = (const char **)&argv[i + 1];
            config->assembly_argc = argc - i - 1;
            break;
        }
    }
    
    if (!config->assembly_path && !config->verify_internal_calls) {
        fprintf(stderr, "Error: No assembly specified\n");
        print_usage(argv[0]);
        return 1;
    }
    
    return 0;
}

/* ============================================================================
 * Debug Callbacks
 * ============================================================================ */

static void on_method_enter(iron_exec_context_t *ctx, iron_runtime_method_t *method)
{
    (void)ctx;
    if (method && method->name) {
        printf("[TRACE] Enter: %s.%s\n", 
               method->declaring_type ? method->declaring_type->name : "?",
               method->name);
    }
}

static void on_method_exit(iron_exec_context_t *ctx, iron_runtime_method_t *method)
{
    (void)ctx;
    if (method && method->name) {
        printf("[TRACE] Exit: %s.%s\n",
               method->declaring_type ? method->declaring_type->name : "?",
               method->name);
    }
}

static void on_exception(iron_exec_context_t *ctx, iron_exception_t *ex)
{
    (void)ctx;
    if (ex) {
        iron_runtime_type_t *exception_type;

        exception_type = IRON_GC_HEADER(ex)->type;
        printf("[EXCEPTION] %s\n", exception_type ? exception_type->name : "Exception");
    }
}

/* ============================================================================
 * Main Entry Point
 * ============================================================================ */

/* Host failures are always reported, whatever the log level. */
static int report_failure(const char *what, iron_result_t result)
{
    fprintf(stderr, "ironnet: %s: %s\n", what, result.message ? result.message : iron_error_str(result.error));
    return 1;
}

int main(int argc, char **argv)
{
    ironnet_config_t config;
    iron_result_t result;
    iron_domain_t *domain = NULL;
    iron_exec_context_t *ctx = NULL;
    iron_exec_config_t exec_config = IRON_EXEC_DEFAULT_CONFIG;
    iron_assembly_t *corlib = NULL;
    iron_assembly_t *main_assembly = NULL;
    iron_host_config_t host_config;
    iron_host_t host;
    char *base_path = NULL;
    int exit_code = 0;
    int i;
    
    /* Parse command line */
    memset(&host, 0, sizeof(host));
    config_init(&config);
    i = parse_args(argc, argv, &config);
    if (i != 0) {
        config_cleanup(&config);
        return i < 0 ? 0 : i;
    }
    
    /* Initialize debug system */
    iron_debug_init();
    if (config.debug_mode) {
        iron_debug_enable(IRON_TRUE);
        iron_debug_set_level(config.debug_level);
        iron_debug_set_components(config.debug_components);
        if (config.no_color) {
            iron_debug_config_t dbg_cfg;
            iron_debug_get_config(&dbg_cfg);
            dbg_cfg.colorize = IRON_FALSE;
            iron_debug_set_config(&dbg_cfg);
        }
    }
    
    /* Initialize runtime */
    result = iron_init();
    if (!IRON_RESULT_OK(result)) {
        fprintf(stderr, "Error: Failed to initialize runtime: %s\n", result.message);
        config_cleanup(&config);
        return 1;
    }
    
    IRON_INFO_CORE("IronNet initialized");
    IRON_INFO_CORE("Assembly: %s", config.assembly_path ? config.assembly_path : "(none)");
    IRON_INFO_CORE("Corlib: %s", config.corlib_path);
    IRON_DEBUG_CORE("Debug level: %s", iron_debug_level_name(config.debug_level));
    
    /* The application directory, where referenced assemblies are probed first, is the program's directory. */
    base_path = NULL;
    if (config.assembly_path) {
        const char *separator = strrchr(config.assembly_path, '/');
        const char *backslash = strrchr(config.assembly_path, '\\');

        if (backslash && (!separator || backslash > separator)) {
            separator = backslash;
        }
        if (separator) {
            base_path = (char *)malloc((size_t)(separator - config.assembly_path) + 1);
            if (base_path) {
                memcpy(base_path, config.assembly_path, (size_t)(separator - config.assembly_path));
                base_path[separator - config.assembly_path] = '\0';
            }
        }
    }

    if (config.gc_threshold_set) {
        exec_config.gc.threshold = config.gc_threshold;
    }
    exec_config.engine = config.engine;
    memset(&host_config, 0, sizeof(host_config));
    host_config.corlib_path = config.corlib_path;
    host_config.base_path = base_path;
    host_config.search_paths = config.search_paths;
    host_config.search_path_count = (iron_u32)config.search_path_count;
    host_config.exec_config = &exec_config;
    IRON_INFO_CORE("Loading corlib from: %s", config.corlib_path);
    result = iron_host_start(&host, &host_config);
    if (!IRON_RESULT_OK(result)) {
        fprintf(stderr, "ironnet: cannot start with the corlib '%s': %s\n", config.corlib_path, result.message ? result.message : iron_error_str(result.error));
        exit_code = 1;
        goto cleanup;
    }
    domain = host.domain;
    ctx = host.ctx;
    corlib = host.corlib;

    /* Set up debug hooks if requested */
    if (config.trace_mode) {
        ctx->on_method_enter = on_method_enter;
        ctx->on_method_exit = on_method_exit;
        ctx->on_exception = on_exception;
    }

    if (config.verify_internal_calls) {
        exit_code = iron_corlib_verify_internal_calls(ctx, corlib) == 0 ? 0 : 1;
        goto cleanup;
    }

    /* Load main assembly */
    IRON_INFO_CORE("Loading assembly: %s", config.assembly_path);
    
    result = iron_domain_load_assembly(domain, config.assembly_path, &main_assembly);
    if (!IRON_RESULT_OK(result)) {
        fprintf(stderr, "ironnet: cannot load '%s': %s\n", config.assembly_path, result.message ? result.message : iron_error_str(result.error));
        exit_code = 1;
        goto cleanup;
    }
    IRON_INFO_CORE("Assembly loaded successfully");
    
    /* Disassemble if requested */
    if (config.disasm_mode) {
        if (corlib) {
            printf("\n*** CORLIB ***\n");
            iron_disasm_assembly(corlib);
        }
        printf("\n*** MAIN ASSEMBLY ***\n");
        iron_disasm_assembly(main_assembly);
    }
    
    /* Execute */
    if (!iron_assembly_get_entry_point(main_assembly)) {
        fprintf(stderr, "ironnet: '%s' has no entry point\n", config.assembly_path);
        exit_code = 1;
        goto cleanup;
    }
    IRON_INFO_EXEC("Starting execution...");
    IRON_INFO_EXEC("========================================");

    result = iron_host_run(&host, main_assembly, config.assembly_argc, config.assembly_args, &exit_code);
    
    IRON_INFO_EXEC("========================================");
    
    if (!IRON_RESULT_OK(result)) {
        exit_code = report_failure("execution failed", result);
    } else {
        IRON_INFO_EXEC("Execution completed with exit code: %d", exit_code);
    }
    
cleanup:
    IRON_DEBUG_CORE("Cleaning up...");
    iron_host_stop(&host);
    free(base_path);
    iron_shutdown();
    iron_debug_shutdown();
    config_cleanup(&config);
    
    return exit_code;
}
