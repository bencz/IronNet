/*
 * IronNet CLR Interpreter
 * iron.h - Main header file (includes all components)
 * 
 * C11 CLR interpreter supporting:
 * - Windows, Linux and macOS, and portable to BSD, AIX and other POSIX systems
 * - 32- and 64-bit, little- and big-endian CPUs, including strict-alignment ones
 * - Full CLI metadata and IL interpretation
 * - Generics support
 * - Multi-threading with Tasks
 * - Custom corlib with InternalCall support
 */

#ifndef IRON_H
#define IRON_H

/* Core headers */
#include "platform.h"
#include "types.h"
#include "memory.h"

/* Threading */
#include "thread.h"

/* PE/COFF and Metadata */
#include "pe.h"
#include "metadata.h"
#include "opcodes.h"

/* Runtime */
#include "runtime.h"
#include "exec.h"
#include "gc.h"
#include "debug.h"

/* ============================================================================
 * Version Information
 * ============================================================================ */

#define IRON_VERSION_MAJOR 0
#define IRON_VERSION_MINOR 1
#define IRON_VERSION_PATCH 0
#define IRON_VERSION_STRING "0.1.0"

/* ============================================================================
 * Initialization and Shutdown
 * ============================================================================ */

/* Process-wide initialization and shutdown hooks. They do nothing today: each domain carries its own state. */
IRON_API iron_result_t iron_init(void);

IRON_API void iron_shutdown(void);

/* Get version string */
IRON_API const char *iron_version(void);

/* ============================================================================
 * Host startup
 * ============================================================================ */

/* What a host needs to run programs. */
typedef struct iron_host_config {
    const char *corlib_path;                 /* the corlib assembly, loaded first (required) */
    const char *base_path;                   /* the application directory; NULL for "." */
    const char **search_paths;               /* more directories where referenced assemblies are probed */
    iron_u32 search_path_count;
    const iron_exec_config_t *exec_config;   /* NULL for IRON_EXEC_DEFAULT_CONFIG */
    iron_allocator_t *allocator;             /* NULL for the system allocator */
} iron_host_config_t;

/* A domain with its execution context and loaded corlib. abandon is set by iron_host_run when the program's background
 * threads still run after Main and its foreground threads ended: iron_host_stop then leaves the context and domain to
 * the ending process instead of destroying them under those threads. */
typedef struct iron_host {
    iron_domain_t *domain;
    iron_exec_context_t *ctx;
    iron_assembly_t *corlib;
    iron_bool abandon;
} iron_host_t;

/* Creates the domain and its execution context, registers the internal calls and loads the corlib; on failure nothing
 * is left allocated. */
IRON_API iron_result_t iron_host_start(iron_host_t *host, const iron_host_config_t *config);

/* Runs the entry point of assembly, loaded into the host's domain, with argv as its string[] argument, then waits for
 * the foreground threads it started, as .NET does before the process exits. */
IRON_API iron_result_t iron_host_run(iron_host_t *host, iron_assembly_t *assembly, int argc, const char **argv, int *exit_code);

/* Destroys the execution context and the domain; when background threads still run (host->abandon), stops managed
 * execution for good instead (iron_exec_abandon) and leaves both allocated: the caller is expected to end the
 * process. The abandoned context stays reachable from those threads, so leak checkers do not report it. */
IRON_API void iron_host_stop(iron_host_t *host);

/* Starts a host, runs the program in the file at path (or the image in data) and stops the host. */
IRON_API iron_result_t iron_run_assembly(const iron_host_config_t *config, const char *path, int argc, const char **argv, int *exit_code);
IRON_API iron_result_t iron_run_assembly_memory(const iron_host_config_t *config, const iron_u8 *data, iron_size size, int argc, const char **argv,
                                                int *exit_code);

/* ============================================================================
 * Corlib Registration
 * ============================================================================ */

/* Register the built-in corlib internal calls */
IRON_API iron_result_t iron_register_corlib(iron_exec_context_t *ctx);

#endif /* IRON_H */
