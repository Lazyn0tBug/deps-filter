cmake_minimum_required(VERSION 3.22)

# The vcpkg toolchain is chosen by CMakePresets.json (or -DCMAKE_TOOLCHAIN_FILE),
# never hard-coded here, so the project also configures without vcpkg.
project(deps_filter VERSION 0.2.0 LANGUAGES CXX)

option(DEPS_FILTER_WITH_FOLLY
       "Build the folly-based concurrency backends for comparison" OFF)
option(DEPS_FILTER_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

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
set(CMAKE_DEBUG_POSTFIX _d)

find_package(Threads REQUIRED)
find_package(Boost CONFIG REQUIRED COMPONENTS program_options)
find_package(pugixml CONFIG REQUIRED)
find_package(fmt CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Xlnt CONFIG REQUIRED)

# ---------------------------------------------------------------------------
# deps_filter_core: everything except the command line, so tests can link it.
add_library(deps_filter_core STATIC
    src/core/concurrency.cpp
    src/core/filter_rules.cpp
    src/core/logging.cpp
    src/core/pom_finder.cpp
    src/core/pom_reader.cpp
    src/core/report.cpp
    src/core/text.cpp)
target_include_directories(deps_filter_core PUBLIC src)
target_link_libraries(deps_filter_core
    PUBLIC
        fmt::fmt
        spdlog::spdlog
    PRIVATE
        Threads::Threads
        Boost::headers
        pugixml::pugixml
        xlnt::xlnt)

add_executable(deps_filter
    src/app/main.cpp
    src/app/options.cpp)
target_link_libraries(deps_filter PRIVATE
    deps_filter_core
    Boost::program_options)

if(DEPS_FILTER_WITH_FOLLY)
    find_package(folly CONFIG REQUIRED)
    target_link_libraries(deps_filter_core PUBLIC Folly::folly)
    # PUBLIC: the mode list in concurrency.h depends on it
    target_compile_definitions(deps_filter_core PUBLIC DEPS_FILTER_WITH_FOLLY=1)
endif()

if(WIN32)
    # Boost.Asio needs Winsock even for thread_pool; _WIN32_WINNT silences
    # Asio's "please define _WIN32_WINNT" warning (Windows 10).
    target_compile_definitions(deps_filter_core PUBLIC _WIN32_WINNT=0x0A00 NOMINMAX)
    target_link_libraries(deps_filter_core PRIVATE ws2_32 mswsock)
endif()

foreach(_target IN ITEMS deps_filter_core deps_filter)
    if(MSVC)
        # /utf-8: sources and execution charset are UTF-8 (Chinese literals).
        # /permissive-: standard conformance. /Zc:__cplusplus: correct macro value.
        target_compile_options(${_target} PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus /EHsc)
        if(DEPS_FILTER_WARNINGS_AS_ERRORS)
            target_compile_options(${_target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${_target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
        if(DEPS_FILTER_WARNINGS_AS_ERRORS)
            target_compile_options(${_target} PRIVATE -Werror)
        endif()
    endif()
endforeach()
