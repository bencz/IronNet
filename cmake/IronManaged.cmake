# Builds the managed corlib and the example programs with the C# compiler of the installed .NET SDK, registers every
# example as a CTest test, and provides the iron_reference_outputs target that regenerates the expected outputs by
# running the same programs on real .NET.

set(IRON_REFERENCE_DOTNET_VERSION "10.0" CACHE STRING
    "Major.minor version of the .NET runtime whose behavior the expected outputs record")

find_program(IRON_DOTNET NAMES dotnet)
if(NOT IRON_DOTNET)
    message(STATUS "dotnet not found: the corlib and the example programs are not built")
    return()
endif()

execute_process(COMMAND "${IRON_DOTNET}" --list-sdks OUTPUT_VARIABLE iron_sdk_list OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE iron_sdk_result)
string(REPLACE "\n" ";" iron_sdk_lines "${iron_sdk_list}")
set(iron_sdk_line "")
if(iron_sdk_result EQUAL 0 AND iron_sdk_lines)
    list(GET iron_sdk_lines -1 iron_sdk_line)
endif()
if(NOT iron_sdk_line MATCHES "^([^ ]+) \\[(.+)\\]$")
    message(STATUS "dotnet lists no SDK: the corlib and the example programs are not built")
    return()
endif()
set(iron_sdk_dir "${CMAKE_MATCH_2}/${CMAKE_MATCH_1}")
get_filename_component(iron_dotnet_root "${CMAKE_MATCH_2}" DIRECTORY)
set(iron_csc "${iron_sdk_dir}/Roslyn/bincore/csc.dll")
if(NOT EXISTS "${iron_csc}")
    message(FATAL_ERROR "csc.dll not found at ${iron_csc}")
endif()

set(IRON_MANAGED_DIR "${PROJECT_BINARY_DIR}/managed")
set(IRON_CORLIB "${IRON_MANAGED_DIR}/corlib.dll")
set(iron_csc_common -nologo -nostdlib -noconfig -langversion:latest -nullable:disable -unsafe+ -warn:4 -warnaserror+)

# The corlib sources go through a response file: their number keeps growing past command-line length limits.
file(GLOB_RECURSE iron_corlib_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/corlib/System/*.cs")
set(iron_corlib_quoted ${iron_corlib_sources})
list(TRANSFORM iron_corlib_quoted PREPEND "\"")
list(TRANSFORM iron_corlib_quoted APPEND "\"")
list(JOIN iron_corlib_quoted "\n" iron_corlib_response)
# Rewritten only when the list changes, and a dependency of corlib.dll, so adding or removing a source rebuilds it.
file(CONFIGURE OUTPUT "${IRON_MANAGED_DIR}/corlib.rsp" CONTENT "${iron_corlib_response}\n" @ONLY)
add_custom_command(
    OUTPUT "${IRON_CORLIB}"
    COMMAND "${IRON_DOTNET}" "${iron_csc}" ${iron_csc_common} -runtimemetadataversion:v4.0.30319 -target:library
            "-out:${IRON_CORLIB}" "@${IRON_MANAGED_DIR}/corlib.rsp"
    DEPENDS ${iron_corlib_sources} "${IRON_MANAGED_DIR}/corlib.rsp"
    COMMENT "Compiling corlib.dll"
    VERBATIM
)

# examples/*.cs must exit with code 0; examples/fatal/*.cs must end the process the way .NET does (stack overflow,
# unhandled exception), and their tests compare the first line .NET writes to stderr. An example runs with the
# command-line arguments listed one per line in <name>.args beside it, when that file exists, and reads <name>.stdin as
# standard input when that file exists (the null device otherwise).
file(GLOB iron_example_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/examples/*.cs")
file(GLOB iron_fatal_example_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/examples/fatal/*.cs")
set(iron_example_outputs)
set(iron_example_names)
set(iron_fatal_example_names)
# examples/lib/*.cs are libraries. An example that lists library names, one per line, in <name>.refs beside it is
# compiled against them and finds them beside it at run time, where assembly binding probes.
file(GLOB iron_example_library_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/examples/lib/*.cs")
foreach(source IN LISTS iron_example_library_sources)
    get_filename_component(name "${source}" NAME_WE)
    set(output "${IRON_MANAGED_DIR}/${name}.dll")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${IRON_DOTNET}" "${iron_csc}" ${iron_csc_common} -target:library "-reference:${IRON_CORLIB}" "-out:${output}"
                "${source}"
        DEPENDS "${source}" "${IRON_CORLIB}"
        COMMENT "Compiling ${name}.dll"
        VERBATIM
    )
    list(APPEND iron_example_outputs "${output}")
endforeach()
foreach(source IN LISTS iron_example_sources iron_fatal_example_sources)
    get_filename_component(name "${source}" NAME_WE)
    get_filename_component(source_dir "${source}" DIRECTORY)
    set(output "${IRON_MANAGED_DIR}/${name}.exe")
    set(library_references)
    set(library_outputs)
    if(EXISTS "${source_dir}/${name}.refs")
        file(STRINGS "${source_dir}/${name}.refs" libraries)
        foreach(library IN LISTS libraries)
            list(APPEND library_references "-reference:${IRON_MANAGED_DIR}/${library}.dll")
            list(APPEND library_outputs "${IRON_MANAGED_DIR}/${library}.dll")
        endforeach()
    endif()
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${IRON_DOTNET}" "${iron_csc}" ${iron_csc_common} -target:exe "-reference:${IRON_CORLIB}" ${library_references}
                "-out:${output}" "${source}"
        DEPENDS "${source}" "${IRON_CORLIB}" ${library_outputs}
        COMMENT "Compiling ${name}.exe"
        VERBATIM
    )
    list(APPEND iron_example_outputs "${output}")
    if(source IN_LIST iron_fatal_example_sources)
        list(APPEND iron_fatal_example_names "${name}")
    else()
        list(APPEND iron_example_names "${name}")
    endif()
endforeach()
add_custom_target(iron_managed ALL DEPENDS "${IRON_CORLIB}" ${iron_example_outputs})

# Examples that do not pass yet, each with the review finding that explains it (examples/expected/known-failures.cmake).
# They run with WILL_FAIL, so fixing one makes its test fail until it is removed from the list. Every example also runs
# a second time under --gc-stress, which collects before each allocation and so exposes unrooted references, and a
# third time on the old interpreter (--engine old) while both engines exist (docs/design/ironir.md, section 14),
# except the examples of behavior only IronIR has.
set(IRON_IR_ONLY_EXAMPLES
    # Deep recursion (100,000 frames): the old interpreter recurses in C and overflows the native stack first.
    IrCallTest
    # Two-pass exception dispatch: the old interpreter runs an outer filter after the inner finally blocks, and cannot
    # resolve the catch type of a generic method.
    IrExceptionTest
)
set(IRON_KNOWN_FAILING_EXAMPLES)
set(IRON_KNOWN_FAILING_STRESS_EXAMPLES)
set(IRON_UNSTABLE_STRESS_EXAMPLES)
include("${PROJECT_SOURCE_DIR}/examples/expected/known-failures.cmake")

if(TARGET ironnet)
    foreach(name IN LISTS iron_example_names)
        foreach(mode IN ITEMS normal stress old)
            if(mode STREQUAL "old" AND name IN_LIST IRON_IR_ONLY_EXAMPLES)
                continue()
            endif()
            if(mode STREQUAL "normal")
                set(test_name managed.${name})
                set(host_options "")
                set(timeout 120)
            elseif(mode STREQUAL "old")
                set(test_name managed.old.${name})
                set(host_options --engine old)
                set(timeout 120)
            else()
                set(test_name managed.stress.${name})
                set(host_options "--gc-stress")
                set(timeout 600)
            endif()
            add_test(NAME ${test_name}
                     COMMAND "${CMAKE_COMMAND}"
                             "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
                             "-DIRONNET=$<TARGET_FILE:ironnet>"
                             "-DHOST_OPTIONS=${host_options}"
                             "-DPROGRAM_ARGUMENTS=${PROJECT_SOURCE_DIR}/examples/${name}.args"
                             "-DPROGRAM_INPUT=${PROJECT_SOURCE_DIR}/examples/${name}.stdin"
                             "-DCORLIB=${IRON_CORLIB}"
                             "-DPROGRAM=${IRON_MANAGED_DIR}/${name}.exe"
                             "-DEXPECTED=${PROJECT_SOURCE_DIR}/examples/expected/${name}.out"
                             -P "${PROJECT_SOURCE_DIR}/cmake/IronRunExample.cmake")
            set_tests_properties(${test_name} PROPERTIES TIMEOUT ${timeout} LABELS "managed;${mode}")
            if(mode STREQUAL "stress" AND name IN_LIST IRON_UNSTABLE_STRESS_EXAMPLES)
                set_tests_properties(${test_name} PROPERTIES DISABLED TRUE)
            elseif(name IN_LIST IRON_KNOWN_FAILING_EXAMPLES OR
                   (mode STREQUAL "stress" AND name IN_LIST IRON_KNOWN_FAILING_STRESS_EXAMPLES))
                set_tests_properties(${test_name} PROPERTIES WILL_FAIL TRUE)
            endif()
        endforeach()
    endforeach()

    add_test(NAME managed.internal-calls COMMAND ironnet --corlib "${IRON_CORLIB}" --verify-internal-calls)
    set_tests_properties(managed.internal-calls PROPERTIES TIMEOUT 120 LABELS managed)

    if(TARGET iron_image_tests)
        # RethrowTest has fat methods with exception sections and nested types, GenericTest generic definitions and
        # instantiations, and ValueTypeTest field accesses through objects and byrefs: the malformed image checks
        # corrupt all three.
        add_test(NAME iron.images COMMAND iron_image_tests "${IRON_CORLIB}" "${IRON_MANAGED_DIR}/RethrowTest.exe"
                                          "${IRON_MANAGED_DIR}/GenericTest.exe" "${IRON_MANAGED_DIR}/ValueTypeTest.exe")
        set_tests_properties(iron.images PROPERTIES TIMEOUT 300 LABELS native)
    endif()
    if(TARGET iron_type_system_tests)
        # The loader's method tables answer the dispatch questions MethodTableTest answers on .NET. A System.Runtime.dll
        # of the installed .NET runtime, a facade whose types are forwarded to System.Private.CoreLib, checks the
        # forwarders.
        file(GLOB iron_shared_frameworks LIST_DIRECTORIES true
             "${iron_dotnet_root}/shared/Microsoft.NETCore.App/${IRON_REFERENCE_DOTNET_VERSION}.*")
        set(iron_forwarding_facade)
        if(iron_shared_frameworks)
            list(SORT iron_shared_frameworks COMPARE NATURAL)
            list(GET iron_shared_frameworks -1 iron_shared_framework)
            if(EXISTS "${iron_shared_framework}/System.Runtime.dll")
                set(iron_forwarding_facade "${iron_shared_framework}/System.Runtime.dll")
            endif()
        endif()
        add_test(NAME iron.type-system COMMAND iron_type_system_tests "${IRON_CORLIB}" "${IRON_MANAGED_DIR}/MethodTableTest.exe"
                                               ${iron_forwarding_facade})
        set_tests_properties(iron.type-system PROPERTIES TIMEOUT 120 LABELS native)
    endif()
    if(TARGET iron_context_tests)
        # FinalizerTest starts the finalizer thread; two contexts in turn must each stop and join theirs.
        add_test(NAME iron.contexts COMMAND iron_context_tests "${IRON_CORLIB}" "${IRON_MANAGED_DIR}/FinalizerTest.exe")
        set_tests_properties(iron.contexts PROPERTIES TIMEOUT 120 LABELS native)
    endif()

    foreach(name IN LISTS iron_fatal_example_names)
        add_test(NAME managed.fatal.${name}
                 COMMAND "${CMAKE_COMMAND}"
                         "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
                         "-DIRONNET=$<TARGET_FILE:ironnet>"
                         "-DPROGRAM_ARGUMENTS=${PROJECT_SOURCE_DIR}/examples/fatal/${name}.args"
                         "-DPROGRAM_INPUT=${PROJECT_SOURCE_DIR}/examples/fatal/${name}.stdin"
                         "-DCORLIB=${IRON_CORLIB}"
                         "-DPROGRAM=${IRON_MANAGED_DIR}/${name}.exe"
                         "-DEXPECTED=${PROJECT_SOURCE_DIR}/examples/expected/fatal/${name}.out"
                         "-DEXPECTED_ERROR=${PROJECT_SOURCE_DIR}/examples/expected/fatal/${name}.err"
                         -P "${PROJECT_SOURCE_DIR}/cmake/IronRunExample.cmake")
        set_tests_properties(managed.fatal.${name} PROPERTIES TIMEOUT 120 LABELS "managed;fatal")
        if(name IN_LIST IRON_KNOWN_FAILING_EXAMPLES)
            set_tests_properties(managed.fatal.${name} PROPERTIES WILL_FAIL TRUE)
        endif()
    endforeach()
endif()

# Reference outputs: the same sources compiled against the real reference assemblies and run on real .NET.
file(GLOB iron_ref_packs LIST_DIRECTORIES true
     "${iron_dotnet_root}/packs/Microsoft.NETCore.App.Ref/${IRON_REFERENCE_DOTNET_VERSION}.*")
if(iron_ref_packs)
    list(SORT iron_ref_packs COMPARE NATURAL)
    list(GET iron_ref_packs -1 iron_ref_pack)
    add_custom_target(iron_reference_outputs
        COMMAND "${CMAKE_COMMAND}"
                "-DDOTNET=${IRON_DOTNET}"
                "-DCSC=${iron_csc}"
                "-DFRAMEWORK_VERSION=${IRON_REFERENCE_DOTNET_VERSION}"
                "-DREFERENCE_DIR=${iron_ref_pack}/ref/net${IRON_REFERENCE_DOTNET_VERSION}"
                "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}/examples"
                "-DWORK_DIR=${PROJECT_BINARY_DIR}/reference"
                "-DOUTPUT_DIR=${PROJECT_SOURCE_DIR}/examples/expected"
                -P "${PROJECT_SOURCE_DIR}/cmake/IronReferenceOutputs.cmake"
        COMMENT "Running the examples on .NET ${IRON_REFERENCE_DOTNET_VERSION} to regenerate examples/expected"
        VERBATIM
    )
else()
    message(STATUS
            "No .NET ${IRON_REFERENCE_DOTNET_VERSION} reference pack: the iron_reference_outputs target is not available")
endif()
