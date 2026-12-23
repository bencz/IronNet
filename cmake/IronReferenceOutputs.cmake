# Compiles each example against the reference assemblies of real .NET, runs it there, and writes its standard output
# to OUTPUT_DIR/<name>.out (cmake -P). The programs of SOURCE_DIR/fatal must end with a non-zero exit code; their
# output goes to OUTPUT_DIR/fatal/<name>.out and the first line of their stderr to OUTPUT_DIR/fatal/<name>.err. A
# program that ends differently gets no expected output and fails the run after all programs were tried.
# Inputs: DOTNET, CSC, FRAMEWORK_VERSION, REFERENCE_DIR (the reference assemblies), SOURCE_DIR (the examples),
# WORK_DIR, OUTPUT_DIR.

file(MAKE_DIRECTORY "${WORK_DIR}" "${OUTPUT_DIR}")

# The reference assemblies go through a response file: there are too many for a command line on some systems.
file(GLOB references "${REFERENCE_DIR}/*.dll")
list(TRANSFORM references PREPEND "-reference:\"")
list(TRANSFORM references APPEND "\"")
list(JOIN references "\n" response)
file(WRITE "${WORK_DIR}/references.rsp" "${response}\n")
file(GLOB SOURCES "${SOURCE_DIR}/*.cs")
file(GLOB LIBRARY_SOURCES "${SOURCE_DIR}/lib/*.cs")
file(GLOB FATAL_SOURCES "${SOURCE_DIR}/fatal/*.cs")
file(MAKE_DIRECTORY "${OUTPUT_DIR}/fatal")

# The corlib implements globalization in invariant mode, so the reference runs use it too: without it .NET formats with
# the machine's culture (en-US prints infinity as "∞" and dates as M/d/yyyy).
set(runtime_config "${WORK_DIR}/reference.runtimeconfig.json")
file(WRITE "${runtime_config}" "{\n  \"runtimeOptions\": {\n    \"tfm\": \"net${FRAMEWORK_VERSION}\",\n"
     "    \"framework\": { \"name\": \"Microsoft.NETCore.App\", \"version\": \"${FRAMEWORK_VERSION}.0\" },\n"
     "    \"configProperties\": { \"System.Globalization.Invariant\": true }\n  }\n}\n")

set(failures)
# SOURCE_DIR/lib/*.cs are libraries, built beside the programs; a program lists those it uses in <name>.refs.
foreach(source IN LISTS LIBRARY_SOURCES)
    get_filename_component(name "${source}" NAME_WE)
    execute_process(
        COMMAND "${DOTNET}" "${CSC}" -nologo -nostdlib -noconfig -langversion:latest -nullable:disable -unsafe+ -target:library
                "@${WORK_DIR}/references.rsp" "-out:${WORK_DIR}/${name}.dll" "${source}"
        RESULT_VARIABLE compile_result
        OUTPUT_VARIABLE compile_output
        ERROR_VARIABLE compile_output
    )
    if(NOT compile_result EQUAL 0)
        message(WARNING "${name}: library compilation for .NET failed\n${compile_output}")
        list(APPEND failures "${name}")
    endif()
endforeach()
foreach(source IN LISTS SOURCES FATAL_SOURCES)
    set(fatal FALSE)
    if(source IN_LIST FATAL_SOURCES)
        set(fatal TRUE)
    endif()
    get_filename_component(name "${source}" NAME_WE)
    get_filename_component(source_dir "${source}" DIRECTORY)
    set(assembly "${WORK_DIR}/${name}.dll")
    set(library_references)
    if(EXISTS "${source_dir}/${name}.refs")
        file(STRINGS "${source_dir}/${name}.refs" libraries)
        foreach(library IN LISTS libraries)
            list(APPEND library_references "-reference:${WORK_DIR}/${library}.dll")
        endforeach()
    endif()
    execute_process(
        COMMAND "${DOTNET}" "${CSC}" -nologo -nostdlib -noconfig -langversion:latest -nullable:disable -unsafe+ -target:exe
                "@${WORK_DIR}/references.rsp" ${library_references} "-out:${assembly}" "${source}"
        RESULT_VARIABLE compile_result
        OUTPUT_VARIABLE compile_output
        ERROR_VARIABLE compile_output
    )
    if(NOT compile_result EQUAL 0)
        message(WARNING "${name}: compilation for .NET failed\n${compile_output}")
        list(APPEND failures "${name}")
        continue()
    endif()

    set(program_arguments)
    if(EXISTS "${source_dir}/${name}.args")
        file(STRINGS "${source_dir}/${name}.args" program_arguments)
    endif()
    # Standard input is <name>.stdin beside the source when it exists, the null device otherwise.
    if(EXISTS "${source_dir}/${name}.stdin")
        set(program_input "${source_dir}/${name}.stdin")
    elseif(CMAKE_HOST_WIN32)
        set(program_input NUL)
    else()
        set(program_input /dev/null)
    endif()

    execute_process(
        COMMAND "${DOTNET}" exec --runtimeconfig "${runtime_config}" "${assembly}" ${program_arguments}
        INPUT_FILE "${program_input}"
        OUTPUT_VARIABLE output
        ERROR_VARIABLE errors
        RESULT_VARIABLE exit_code
        TIMEOUT 120
    )
    string(REPLACE "\r\n" "\n" output "${output}")
    if(fatal)
        string(REPLACE "\r" "" errors "${errors}")
        string(REGEX MATCH "^[^\n]*" first_error "${errors}")
        if(exit_code STREQUAL "0" OR first_error STREQUAL "")
            message(WARNING "${name}: expected a failing exit on .NET ${FRAMEWORK_VERSION}, got ${exit_code}\n${output}\n${errors}")
            list(APPEND failures "${name}")
            continue()
        endif()
        file(WRITE "${OUTPUT_DIR}/fatal/${name}.out" "${output}")
        file(WRITE "${OUTPUT_DIR}/fatal/${name}.err" "${first_error}\n")
        message(STATUS "${name}: reference output and error written")
        continue()
    endif()
    if(NOT exit_code STREQUAL "0")
        message(WARNING "${name}: exit code ${exit_code} on .NET ${FRAMEWORK_VERSION}\n${output}\n${errors}")
        list(APPEND failures "${name}")
        continue()
    endif()
    file(WRITE "${OUTPUT_DIR}/${name}.out" "${output}")
    message(STATUS "${name}: reference output written")
endforeach()

if(failures)
    message(FATAL_ERROR "No reference output for: ${failures}")
endif()
