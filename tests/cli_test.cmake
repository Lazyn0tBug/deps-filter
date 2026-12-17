# Runs deps_filter once and checks what it did; used by the command line
# tests in tests/CMakeLists.txt as `cmake -P cli_test.cmake`.
#
#   EXE        the deps_filter executable
#   ARGS       its arguments, separated by '|'
#   EXIT       the expected exit code
#   OUT_DIR    removed before the run; the report and log go there
#   LOG        file whose text is checked (default: stdout + stderr)
#   EXPECT     regular expressions the text must match, separated by '|'
#   REJECT     regular expressions it must not match, separated by '|'
#   REPORT     ON: OUT_DIR must hold exactly one .xlsx; OFF: none
cmake_minimum_required(VERSION 3.22)

if(OUT_DIR)
    file(REMOVE_RECURSE "${OUT_DIR}")
    file(MAKE_DIRECTORY "${OUT_DIR}")
endif()

string(REPLACE "|" ";" args "${ARGS}")
execute_process(
    COMMAND "${EXE}" ${args}
    RESULT_VARIABLE exit_code
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
set(console "${out}${err}")

if(NOT exit_code STREQUAL EXIT)
    message(FATAL_ERROR
        "exit code ${exit_code}, expected ${EXIT}\n--- output ---\n${console}")
endif()

if(LOG)
    if(NOT EXISTS "${LOG}")
        message(FATAL_ERROR "no log file ${LOG}\n--- output ---\n${console}")
    endif()
    file(READ "${LOG}" text)
else()
    set(text "${console}")
endif()

string(REPLACE "|" ";" expects "${EXPECT}")
foreach(pattern IN LISTS expects)
    if(NOT text MATCHES "${pattern}")
        message(FATAL_ERROR "missing: ${pattern}\n--- text ---\n${text}")
    endif()
endforeach()
string(REPLACE "|" ";" rejects "${REJECT}")
foreach(pattern IN LISTS rejects)
    if(text MATCHES "${pattern}")
        message(FATAL_ERROR "unexpected: ${pattern}\n--- text ---\n${text}")
    endif()
endforeach()

if(DEFINED REPORT)
    file(GLOB reports "${OUT_DIR}/*.xlsx")
    list(LENGTH reports count)
    if(REPORT AND NOT count EQUAL 1)
        message(FATAL_ERROR "expected one report in ${OUT_DIR}, found ${count}")
    elseif(NOT REPORT AND NOT count EQUAL 0)
        message(FATAL_ERROR "expected no report in ${OUT_DIR}, found ${count}")
    endif()
endif()
