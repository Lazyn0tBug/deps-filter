// Command line of deps_filter.
#pragma once

#include "core/common/concurrency.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <spdlog/common.h>
#include <string>

namespace deps_filter::app
{
/* Process exit codes. */
enum ExitCode : int
{
    exit_ok            = 0,  // report written, every pom file read
    exit_failure       = 1,  // nothing (or no usable report) produced
    exit_usage         = 2,  // bad command line
    exit_partial_input = 3,  // report written, but some input was not read
};

struct Options
{
        std::filesystem::path     include;
        std::filesystem::path     output;
        std::filesystem::path     filter;
        std::filesystem::path     log_file;
        bool                      log_file_given {};  // --log-file was used
        std::string               format;
        ConcurrencyMode           mode {default_concurrency_mode};
        std::size_t               jobs {1};
        spdlog::level::level_enum log_level {spdlog::level::info};
};

/* "deps_filter 0.2.0", plus the optional parts built in. */
std::string version_text();

/* Parsed options, or nothing when the program should exit right away
 * (--help, --version, or a usage error already printed); `exit_code` then
 * holds the code. */
std::optional< Options > parse_options(int argc, char* argv[], int& exit_code);
}  // namespace deps_filter::app
