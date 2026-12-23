# Runs one managed example on IronNet (cmake -P). It passes when the program prints exactly the text of EXPECTED (line
# endings normalized) and exits with code 0; with EXPECTED_ERROR, it must instead exit with a non-zero code and write
# that file's first line as a whole line on stderr (not necessarily first: an emulator may print before it). A missing
# expected file is a failure.
# Inputs: IRONNET, CORLIB, PROGRAM, EXPECTED, and optionally EXPECTED_ERROR, HOST_OPTIONS (extra ironnet options),
# PROGRAM_ARGUMENTS (a file with one program argument per line, used when it exists), PROGRAM_INPUT (a file fed to
# standard input when it exists; the null device otherwise) and EMULATOR (the command that runs target binaries when
# cross-compiling).

if(NOT EXISTS "${EXPECTED}")
    message(FATAL_ERROR "No expected output ${EXPECTED}: regenerate it with the iron_reference_outputs target")
endif()

set(program_arguments)
if(PROGRAM_ARGUMENTS AND EXISTS "${PROGRAM_ARGUMENTS}")
    file(STRINGS "${PROGRAM_ARGUMENTS}" program_arguments)
endif()
if(PROGRAM_INPUT AND EXISTS "${PROGRAM_INPUT}")
    set(program_input "${PROGRAM_INPUT}")
elseif(CMAKE_HOST_WIN32)
    set(program_input NUL)
else()
    set(program_input /dev/null)
endif()

execute_process(
    COMMAND ${EMULATOR} "${IRONNET}" ${HOST_OPTIONS} --corlib "${CORLIB}" "${PROGRAM}" ${program_arguments}
    INPUT_FILE "${program_input}"
    OUTPUT_VARIABLE actual
    ERROR_VARIABLE errors
    RESULT_VARIABLE exit_code
)

if(EXPECTED_ERROR)
    if(NOT EXISTS "${EXPECTED_ERROR}")
        message(FATAL_ERROR "No expected error ${EXPECTED_ERROR}: regenerate it with the iron_reference_outputs target")
    endif()
    file(STRINGS "${EXPECTED_ERROR}" expected_error LIMIT_COUNT 1)
    string(REPLACE "\r" "" errors_lf "${errors}")
    # A whole-line search on the text itself: stderr may contain ';' or '[', which CMake lists would split or join.
    string(FIND "\n${errors_lf}\n" "\n${expected_error}\n" error_position)
    if(exit_code STREQUAL "0" OR error_position EQUAL -1)
        message(FATAL_ERROR "Expected a failing exit and the error \"${expected_error}\"\n"
                            "Exit code ${exit_code}\n--- stdout ---\n${actual}\n--- stderr ---\n${errors}")
    endif()
elseif(NOT exit_code STREQUAL "0")
    message(FATAL_ERROR "Exit code ${exit_code}\n--- stdout ---\n${actual}\n--- stderr ---\n${errors}")
endif()

file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
string(REPLACE "\r\n" "\n" actual "${actual}")
# Splits the first line off text: line receives it (or "<end of output>" when text is empty), rest the remainder.
function(iron_take_line text line_variable rest_variable)
    if(text STREQUAL "")
        set(${line_variable} "<end of output>" PARENT_SCOPE)
        set(${rest_variable} "" PARENT_SCOPE)
        return()
    endif()
    string(FIND "${text}" "\n" newline)
    if(newline EQUAL -1)
        set(${line_variable} "${text}" PARENT_SCOPE)
        set(${rest_variable} "" PARENT_SCOPE)
    else()
        string(SUBSTRING "${text}" 0 ${newline} first)
        math(EXPR next "${newline} + 1")
        string(SUBSTRING "${text}" ${next} -1 remainder)
        set(${line_variable} "${first}" PARENT_SCOPE)
        set(${rest_variable} "${remainder}" PARENT_SCOPE)
    endif()
endfunction()

if(NOT actual STREQUAL expected)
    # Walks both texts line by line with string operations, so output with ';' or '[' is reported correctly.
    set(expected_rest "${expected}")
    set(actual_rest "${actual}")
    set(line 1)
    while(TRUE)
        iron_take_line("${expected_rest}" expected_line expected_rest)
        iron_take_line("${actual_rest}" actual_line actual_rest)
        if(NOT expected_line STREQUAL actual_line)
            break()
        endif()
        if(expected_rest STREQUAL "" AND actual_rest STREQUAL "")
            set(expected_line "${expected_line} (the texts differ only in their final line ending)")
            break()
        endif()
        math(EXPR line "${line} + 1")
    endwhile()
    message(FATAL_ERROR "Output differs from ${EXPECTED} at line ${line}\n"
                        "expected: ${expected_line}\n"
                        "actual:   ${actual_line}\n"
                        "--- stderr ---\n${errors}")
endif()
