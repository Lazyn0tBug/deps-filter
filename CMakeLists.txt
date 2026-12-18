cmake_minimum_required(VERSION 3.22)

# The vcpkg toolchain is chosen by CMakePresets.json (or -DCMAKE_TOOLCHAIN_FILE),
# never hard-coded here, so the project also configures without vcpkg.
project(deps_filter VERSION 0.2.0 LANGUAGES CXX)

option(DEPS_FILTER_WITH_FOLLY
       "Build the folly-based concurrency backends for comparison" OFF)
option(DEPS_FILTER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
# On by default for this project itself, off when it is pulled into another
# build. Needs doctest (the vcpkg feature "tests", on by default).
if(PROJECT_IS_TOP_LEVEL)
    set(_deps_filter_tests_default ON)
else()
    set(_deps_filter_tests_default OFF)
endif()
option(DEPS_FILTER_BUILD_TESTS "Build the unit tests" ${_deps_filter_tests_default})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to Release for single-config generators only; never override a
# build type the user chose, and leave multi-config generators (Visual Studio,
# Ninja Multi-Config) alone.
get_property(_deps_filter_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT _deps_filter_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Threads REQUIRED)
find_package(CLI11 CONFIG REQUIRED)
find_package(pugixml CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Xlnt CONFIG REQUIRED)

# ---------------------------------------------------------------------------
# deps_filter_core: everything except the command line, so tests can link it.
add_library(deps_filter_core STATIC
    src/core/common/concurrency.cpp
    src/core/common/logging.cpp
    src/core/common/text.cpp
    src/core/model/types.cpp
    src/core/maven/pom_finder.cpp
    src/core/maven/pom_parser.cpp
    src/core/maven/pom_resolver.cpp
    src/core/rules/filter_rules.cpp
    src/core/rules/classification.cpp
    src/core/report/report.cpp
    src/core/scan.cpp)
target_include_directories(deps_filter_core PUBLIC src)
# PUBLIC: the headers themselves need C++20 (operator<=>), so anything that
# links the library, such as the tests, is compiled as C++20 too
target_compile_features(deps_filter_core PUBLIC cxx_std_20)
target_link_libraries(deps_filter_core
    PUBLIC
        fmt::fmt
        spdlog::spdlog
    PRIVATE
        Threads::Threads
        pugixml::pugixml
        xlnt::xlnt)

add_executable(deps_filter
    src/app/main.cpp
    src/app/options.cpp)
target_link_libraries(deps_filter PRIVATE
    deps_filter_core
    CLI11::CLI11)
# shown by --version and in the first log line
target_compile_definitions(deps_filter PRIVATE
    DEPS_FILTER_VERSION="${PROJECT_VERSION}")

if(DEPS_FILTER_WITH_FOLLY)
    find_package(folly CONFIG REQUIRED)
    # folly is confined to this one file; nothing else includes it
    target_sources(deps_filter_core PRIVATE src/core/common/folly_backend.cpp)
    target_link_libraries(deps_filter_core PRIVATE Folly::folly)
    # PUBLIC: the mode list in concurrency.h depends on it, so the library
    # and every user of its headers must agree
    target_compile_definitions(deps_filter_core PUBLIC DEPS_FILTER_WITH_FOLLY=1)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC reports false (maybe-)uninitialized warnings inside folly's
        # own headers (folly/Function.h) once they are inlined here
        set_source_files_properties(src/core/common/folly_backend.cpp PROPERTIES
            COMPILE_OPTIONS "-Wno-maybe-uninitialized;-Wno-uninitialized")
    endif()
endif()

if(WIN32)
    # keep <windows.h> (main.cpp, CLI11) from defining min/max macros
    target_compile_definitions(deps_filter_core PUBLIC NOMINMAX)
endif()

# Warning flags of every target of this project (the tests included).
function(deps_filter_set_warnings target)
    if(MSVC)
        # /utf-8: sources and execution charset are UTF-8 (Chinese literals).
        # /permissive-: standard conformance. /Zc:__cplusplus: correct macro value.
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus /EHsc)
        if(DEPS_FILTER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
        if(DEPS_FILTER_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
        # GCC (seen with 13.3) inlines fmt 9's bigint code from the headers
        # into our files and then reports a memmove in it as out of bounds:
        # a false positive in fmt's code, not ours, that comes and goes with
        # inlining (-Warray-bounds, then -Wstringop-overflow for the same
        # memmove). Silenced only for GCC with fmt older than 10.
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND fmt_VERSION VERSION_LESS 10)
            target_compile_options(${target} PRIVATE -Wno-array-bounds -Wno-stringop-overflow)
        endif()
    endif()
endfunction()

deps_filter_set_warnings(deps_filter_core)
deps_filter_set_warnings(deps_filter)

if(DEPS_FILTER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
