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

add_executable(deps_filter src/main.cpp)

target_link_libraries(deps_filter PRIVATE
    Threads::Threads
    Boost::headers
    Boost::program_options
    pugixml::pugixml
    fmt::fmt
    spdlog::spdlog
    xlnt::xlnt)

if(DEPS_FILTER_WITH_FOLLY)
    find_package(folly CONFIG REQUIRED)
    target_link_libraries(deps_filter PRIVATE Folly::folly)
    target_compile_definitions(deps_filter PRIVATE DEPS_FILTER_WITH_FOLLY=1)
endif()

if(WIN32)
    # Boost.Asio needs Winsock even for thread_pool; _WIN32_WINNT silences
    # Asio's "please define _WIN32_WINNT" warning (Windows 10).
    target_compile_definitions(deps_filter PRIVATE _WIN32_WINNT=0x0A00 NOMINMAX)
    target_link_libraries(deps_filter PRIVATE ws2_32 mswsock)
endif()

if(MSVC)
    # /utf-8: sources and execution charset are UTF-8 (Chinese literals).
    # /permissive-: standard conformance. /Zc:__cplusplus: correct macro value.
    target_compile_options(deps_filter PRIVATE /W4 /utf-8 /permissive- /Zc:__cplusplus /EHsc)
    if(DEPS_FILTER_WARNINGS_AS_ERRORS)
        target_compile_options(deps_filter PRIVATE /WX)
    endif()
else()
    target_compile_options(deps_filter PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    if(DEPS_FILTER_WARNINGS_AS_ERRORS)
        target_compile_options(deps_filter PRIVATE -Werror)
    endif()
endif()
