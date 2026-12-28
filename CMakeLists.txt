cmake_minimum_required(VERSION 3.21)

project(
    IronNet
    VERSION 0.2.0
    DESCRIPTION "Portable ECMA-335 interpreter"
    LANGUAGES C
)

include(CTest)
include(GNUInstallDirs)

option(IRON_BUILD_SHARED "Build IronNet as a shared library" OFF)
option(IRON_BUILD_CLI "Build the IronNet command-line host" ON)
option(IRON_BUILD_TESTS "Build the native test suite" ${BUILD_TESTING})
option(IRON_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(IRON_BUILD_MANAGED "Build the corlib and the example programs with the .NET SDK, and test them" ON)
option(IRON_ENABLE_IPO "Use interprocedural optimization in optimized builds when the toolchain supports it" ON)
option(IRON_BUILD_BENCHMARKS "Build the managed benchmark programs of benchmarks/ (needs IRON_BUILD_MANAGED)" OFF)

get_property(IRON_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT IRON_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(IronWarnings)

if(IRON_ENABLE_IPO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT IRON_IPO_SUPPORTED OUTPUT IRON_IPO_MESSAGE LANGUAGES C)
    if(IRON_IPO_SUPPORTED)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO ON)
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL ON)
    else()
        message(STATUS "Interprocedural optimization is not supported: ${IRON_IPO_MESSAGE}")
    endif()
endif()

set(IRON_SOURCES
    src/core/platform.c
    src/core/memory.c
    src/core/types.c
    src/core/debug.c
    src/core/sha1.c
    src/pe/pe.c
    src/metadata/metadata.c
    src/runtime/opcode_table.c
    src/runtime/exec.c
    src/runtime/domain.c
    src/runtime/assembly.c
    src/runtime/binding.c
    src/runtime/type_loader.c
    src/runtime/well_known.c
    src/runtime/constructed_types.c
    src/runtime/generics.c
    src/runtime/signature.c
    src/runtime/methods.c
    src/runtime/fields.c
    src/runtime/properties.c
    src/runtime/member_lists.c
    src/runtime/method_table.c
    src/runtime/type_relations.c
    src/runtime/type_names.c
    src/runtime/layout.c
    src/runtime/statics.c
    src/runtime/exec_method.c
    src/runtime/monitor.c
    src/runtime/token_cache.c
    src/runtime/ir/ir_check.c
    src/runtime/ir/ir_emit.c
    src/runtime/ir/ir_eh.c
    src/runtime/ir/ir_gcmap.c
    src/runtime/ir/ir_run.c
    src/gc/gc.c
    src/gc/handles.c
    src/gc/finalizer.c
    src/gc/heap.c
    src/gc/size_classes.c
    src/corlib/value.c
    src/corlib/string.c
    src/corlib/object.c
    src/corlib/valuetype.c
    src/corlib/console.c
    src/corlib/math.c
    src/corlib/int32.c
    src/corlib/floating.c
    src/corlib/environment.c
    src/corlib/array.c
    src/corlib/gc.c
    src/corlib/type.c
    src/corlib/reflection.c
    src/corlib/enum.c
    src/corlib/runtime_helpers.c
    src/corlib/threading.c
    src/corlib/marshal.c
    src/corlib/corlib_main.c
    src/disasm/disasm.c
    src/iron.c
)

find_package(Threads REQUIRED)
include(IronPlatform)
iron_platform_sources(IRON_PLATFORM_SOURCES)
list(APPEND IRON_SOURCES ${IRON_PLATFORM_SOURCES})
iron_leak_roots_source(src/gc IRON_LEAK_ROOTS_SOURCE)
list(APPEND IRON_SOURCES ${IRON_LEAK_ROOTS_SOURCE})

if(IRON_BUILD_SHARED)
    add_library(iron SHARED ${IRON_SOURCES})
else()
    add_library(iron STATIC ${IRON_SOURCES})
endif()

add_library(IronNet::iron ALIAS iron)

set_target_properties(iron PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS NO
    C_VISIBILITY_PRESET hidden
)

target_include_directories(iron
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

iron_enable_strict_warnings(iron)
iron_configure_platform(iron)
iron_configure_dispatch(iron)

# Each managed call recurses through the interpreter's C functions. At -O3, GCC inlines so much into the opcode switch
# that one managed call needs about 10 KB of native stack instead of 2 KB, which divides the reachable recursion depth
# by five for about 15% of speed; optimized builds therefore use -O2 until calls stop recursing natively.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(iron PRIVATE $<$<CONFIG:Release>:-O2>)
endif()

target_link_libraries(iron PUBLIC Threads::Threads)

include(IronAtomics)
iron_link_atomics(iron)

# 32-bit glibc keeps a 32-bit time_t and off_t unless asked; ask so dates past 2038 and large files work.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_compile_definitions(iron PRIVATE _FILE_OFFSET_BITS=64 _TIME_BITS=64)
endif()

if(NOT WIN32)
    target_link_libraries(iron PUBLIC m)
endif()

if(IRON_BUILD_CLI)
    add_executable(ironnet src/main.c)
    set_target_properties(ironnet PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(ironnet PRIVATE IronNet::iron)
    iron_enable_strict_warnings(ironnet)
endif()

if(IRON_BUILD_TESTS)
    add_executable(iron_tests tests/test_main.c)
    set_target_properties(iron_tests PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(iron_tests PRIVATE IronNet::iron)
    iron_enable_strict_warnings(iron_tests)
    add_test(NAME iron.unit COMMAND iron_tests)

    add_executable(iron_image_tests tests/test_images.c)
    set_target_properties(iron_image_tests PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(iron_image_tests PRIVATE IronNet::iron)
    iron_enable_strict_warnings(iron_image_tests)

    add_executable(iron_type_system_tests tests/test_type_system.c)
    set_target_properties(iron_type_system_tests PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(iron_type_system_tests PRIVATE IronNet::iron)
    iron_enable_strict_warnings(iron_type_system_tests)

    add_executable(iron_context_tests tests/test_contexts.c)
    set_target_properties(iron_context_tests PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(iron_context_tests PRIVATE IronNet::iron)
    iron_enable_strict_warnings(iron_context_tests)

    add_executable(iron_ir_check_tests tests/test_ir_check.c)
    set_target_properties(iron_ir_check_tests PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED YES
        C_EXTENSIONS NO
    )
    target_link_libraries(iron_ir_check_tests PRIVATE IronNet::iron)
    iron_enable_strict_warnings(iron_ir_check_tests)
endif()

if(IRON_BUILD_MANAGED)
    include(IronManaged)
    # The IronIR front end checks every method body of the corlib and of the examples (docs/design/ironir.md, step 1).
    if(TARGET iron_ir_check_tests AND TARGET iron_managed)
        add_test(NAME iron.ir-check COMMAND iron_ir_check_tests "${IRON_CORLIB}" ${iron_example_outputs})
        set_tests_properties(iron.ir-check PROPERTIES TIMEOUT 600 LABELS native)
    endif()
    if(IRON_BUILD_BENCHMARKS)
        add_subdirectory(benchmarks)
    endif()
endif()

install(
    TARGETS iron
    EXPORT IronNetTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(TARGET ironnet)
    install(TARGETS ironnet RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(DIRECTORY include/iron DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(
    EXPORT IronNetTargets
    FILE IronNetTargets.cmake
    NAMESPACE IronNet::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/IronNet
)
