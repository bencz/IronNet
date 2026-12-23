# Selects the platform backends of the runtime. Portable code never tests the operating system or the compiler: the
# build picks one directory per axis, and each provides the same headers and functions.
#   src/platform/<os>/        posix or windows: iron/thread_types.h, platform.c, thread.c
#   src/platform/<compiler>/  gnu (GCC, Clang, MinGW) or msvc: iron/compiler.h, iron/atomic.h
# The export macro IRON_API comes from a header generated into the build tree (iron/export.h).

include(CheckCSourceCompiles)
include(CheckStructHasMember)
include(CheckSymbolExists)
include(CMakePushCheckState)
include(GenerateExportHeader)

if(WIN32)
    set(IRON_PLATFORM_OS windows)
elseif(UNIX)
    set(IRON_PLATFORM_OS posix)
else()
    message(FATAL_ERROR "IronNet has backends for Windows and POSIX systems only")
endif()

if(MSVC)
    set(IRON_PLATFORM_COMPILER msvc)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang|IBMClang")
    set(IRON_PLATFORM_COMPILER gnu)
else()
    message(FATAL_ERROR "IronNet has backends for GCC, Clang and MSVC only (compiler: ${CMAKE_C_COMPILER_ID})")
endif()

set(IRON_PLATFORM_DIR "${PROJECT_SOURCE_DIR}/src/platform")

# Feature-test macros the POSIX backend needs to see the system's thread and clock interfaces.
set(iron_posix_definitions _POSIX_C_SOURCE=200809L _XOPEN_SOURCE=700)
if(CMAKE_SYSTEM_NAME MATCHES "Linux|Android")
    list(APPEND iron_posix_definitions _GNU_SOURCE)
elseif(APPLE)
    list(APPEND iron_posix_definitions _DARWIN_C_SOURCE)
elseif(CMAKE_SYSTEM_NAME STREQUAL "AIX")
    list(APPEND iron_posix_definitions _ALL_SOURCE)
endif()

# Returns in out_variable the backend sources of the selected platform.
function(iron_platform_sources out_variable)
    set(sources)
    if(IRON_PLATFORM_OS STREQUAL "posix")
        cmake_push_check_state(RESET)
        set(CMAKE_REQUIRED_DEFINITIONS)
        foreach(definition IN LISTS iron_posix_definitions)
            list(APPEND CMAKE_REQUIRED_DEFINITIONS "-D${definition}")
        endforeach()
        set(CMAKE_REQUIRED_LIBRARIES Threads::Threads)
        check_symbol_exists(pthread_getattr_np "pthread.h" IRON_HAVE_PTHREAD_GETATTR_NP)
        check_symbol_exists(pthread_get_stackaddr_np "pthread.h" IRON_HAVE_PTHREAD_GET_STACKADDR_NP)
        check_symbol_exists(getentropy "unistd.h" IRON_HAVE_GETENTROPY)
        check_struct_has_member("struct tm" tm_gmtoff "time.h" IRON_HAVE_TM_GMTOFF LANGUAGE C)
        check_symbol_exists(syslog "syslog.h" IRON_HAVE_SYSLOG)
        check_symbol_exists(MAP_ANONYMOUS "sys/mman.h" IRON_HAVE_MAP_ANONYMOUS)
        cmake_pop_check_state()

        if(NOT IRON_HAVE_MAP_ANONYMOUS)
            message(FATAL_ERROR "The POSIX backend needs MAP_ANONYMOUS from sys/mman.h (the collector's heap mappings); "
                "add the system's visibility macro to iron_posix_definitions")
        endif()

        if(IRON_HAVE_PTHREAD_GETATTR_NP)
            set(stack_bound stack_bound_getattr_np.c)
        elseif(IRON_HAVE_PTHREAD_GET_STACKADDR_NP)
            set(stack_bound stack_bound_get_stackaddr_np.c)
        else()
            set(stack_bound stack_bound_unknown.c)
        endif()
        if(IRON_HAVE_GETENTROPY)
            set(random random_getentropy.c)
        else()
            set(random random_urandom.c)
        endif()
        if(IRON_HAVE_TM_GMTOFF)
            set(tm_offset tm_offset_gmtoff.c)
        else()
            set(tm_offset tm_offset_calendar.c)
        endif()
        if(IRON_HAVE_SYSLOG)
            set(debug_log debug_log_syslog.c)
        else()
            set(debug_log debug_log_none.c)
        endif()
        list(APPEND sources
            "${IRON_PLATFORM_DIR}/posix/platform.c"
            "${IRON_PLATFORM_DIR}/posix/thread.c"
            "${IRON_PLATFORM_DIR}/posix/${stack_bound}"
            "${IRON_PLATFORM_DIR}/posix/${random}"
            "${IRON_PLATFORM_DIR}/posix/${tm_offset}"
            "${IRON_PLATFORM_DIR}/posix/${debug_log}"
        )
        set_source_files_properties(${sources} PROPERTIES COMPILE_DEFINITIONS "${iron_posix_definitions}")
    else()
        list(APPEND sources
            "${IRON_PLATFORM_DIR}/windows/platform.c"
            "${IRON_PLATFORM_DIR}/windows/thread.c"
        )
        set_source_files_properties(${sources} PROPERTIES COMPILE_DEFINITIONS "WIN32_LEAN_AND_MEAN;_WIN32_WINNT=0x0A00")
    endif()
    if(IRON_PLATFORM_COMPILER STREQUAL "msvc")
        list(APPEND sources "${IRON_PLATFORM_DIR}/msvc/atomic.c")
        set_source_files_properties("${IRON_PLATFORM_DIR}/msvc/atomic.c" PROPERTIES
            COMPILE_DEFINITIONS "WIN32_LEAN_AND_MEAN;_WIN32_WINNT=0x0A00")
    endif()
    set(${out_variable} ${sources} PARENT_SCOPE)
endfunction()

# The file of gc_directory that tells the build's leak checker about the collector's mapped memory: root regions when
# LeakSanitizer's interface links with the C flags of the build (AddressSanitizer or LeakSanitizer), nothing otherwise.
function(iron_leak_roots_source gc_directory out_variable)
    check_symbol_exists(__lsan_register_root_region "sanitizer/lsan_interface.h" IRON_HAVE_LSAN_ROOT_REGIONS)
    if(IRON_HAVE_LSAN_ROOT_REGIONS)
        set(${out_variable} "${gc_directory}/leak_roots_lsan.c" PARENT_SCOPE)
    else()
        set(${out_variable} "${gc_directory}/leak_roots_none.c" PARENT_SCOPE)
    endif()
endfunction()

option(IRON_ENABLE_COMPUTED_GOTO "Dispatch the IronIR loop with computed goto where the compiler backend supports it" ON)

# Defines IRON_HAVE_COMPUTED_GOTO on target when the option is on and the compiler backend's IRON_LABEL_ADDRESS and
# IRON_GOTO_ADDRESS compile without any diagnostic under -Wpedantic -Werror; the IronIR loop uses its switch otherwise.
function(iron_configure_dispatch target)
    if(NOT IRON_ENABLE_COMPUTED_GOTO OR NOT IRON_PLATFORM_COMPILER STREQUAL "gnu")
        return()
    endif()
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_INCLUDES "${IRON_PLATFORM_DIR}/${IRON_PLATFORM_COMPILER}")
    set(CMAKE_REQUIRED_FLAGS "-std=c11 -Wall -Wextra -Wpedantic -Werror")
    check_c_source_compiles("
#include \"iron/compiler.h\"
int main(int argc, char **argv)
{
    static void *const labels[] = { IRON_LABEL_ADDRESS(first), IRON_LABEL_ADDRESS(second) };

    (void)argv;
    IRON_GOTO_ADDRESS(labels[argc & 1]);
first:
    return 1;
second:
    return 0;
}" IRON_HAVE_COMPUTED_GOTO)
    cmake_pop_check_state()
    if(IRON_HAVE_COMPUTED_GOTO)
        target_compile_definitions(${target} PRIVATE IRON_HAVE_COMPUTED_GOTO=1)
    endif()
endfunction()

# Adds the selected backend headers and the generated export header to target, and installs them.
function(iron_configure_platform target)
    set(generated "${PROJECT_BINARY_DIR}/include")
    generate_export_header(${target}
        BASE_NAME IRON
        EXPORT_MACRO_NAME IRON_API
        EXPORT_FILE_NAME "${generated}/iron/export.h"
        STATIC_DEFINE IRON_STATIC
    )
    if(IRON_PLATFORM_OS STREQUAL "windows")
        # iron_platform_random_bytes uses BCryptGenRandom.
        target_link_libraries(${target} PRIVATE bcrypt)
    endif()
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "STATIC_LIBRARY")
        target_compile_definitions(${target} PUBLIC IRON_STATIC)
    endif()

    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${generated}>
            $<BUILD_INTERFACE:${IRON_PLATFORM_DIR}/${IRON_PLATFORM_OS}>
            $<BUILD_INTERFACE:${IRON_PLATFORM_DIR}/${IRON_PLATFORM_COMPILER}>
    )
    install(FILES "${generated}/iron/export.h" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/iron)
    install(DIRECTORY "${IRON_PLATFORM_DIR}/${IRON_PLATFORM_OS}/iron" "${IRON_PLATFORM_DIR}/${IRON_PLATFORM_COMPILER}/iron"
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endfunction()
