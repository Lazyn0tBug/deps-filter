/*
 * =====================================================================================
 *
 *       Filename:  main.cpp
 *
 *    Description:  Command line entry of deps_filter.
 *
 *        Version:  1.0
 *        Created:  2023/11/18 20:39:25
 *       Revision:  none
 *       Compiler:  gcc
 *
 *         Author:  Fu Zombo (zombo), fuzombo@hotmail.com
 *   Organization:  marine
 *
 * =====================================================================================
 */

#include "dep_types.h"
#include "dependency.h"
#include "file_utils.h"
#include "utils.h"

#include <boost/program_options.hpp>

#ifdef DEPS_FILTER_WITH_FOLLY
#    include <folly/logging/Init.h>
#endif

#ifdef _WIN32
#    include <windows.h>
#endif

#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <thread>

#ifdef DEPS_FILTER_WITH_FOLLY
// folly only logs its own internals; deps_filter logs through spdlog
FOLLY_INIT_LOGGING_CONFIG(".=WARNING,folly=WARNING");
#endif

std::shared_ptr< spdlog::logger > logger;

namespace
{
/* Process exit codes. */
enum ExitCode : int
{
    exit_ok            = 0,  // report written, every pom file read
    exit_failure       = 1,  // nothing (or no usable report) produced
    exit_usage         = 2,  // bad command line
    exit_partial_input = 3,  // report written, but some pom files failed
};

struct Options
{
        std::filesystem::path     include;
        std::filesystem::path     output;
        std::filesystem::path     filter;
        std::filesystem::path     log_file;
        std::string               format;
        ConcurrencyMode           mode {ConcurrencyMode::boost_thread_pool};
        std::size_t               jobs {1};
        spdlog::level::level_enum log_level {spdlog::level::info};
};

/* Command line arguments are UTF-8 on Linux/macOS. On Windows main()'s
 * narrow argv is in the ANSI code page, which the path constructor from
 * std::string also uses, so the round trip is lossless as long as the name
 * is representable there. Full Unicode argv on Windows comes with the
 * command line rework in a later step. */
std::filesystem::path to_path(const std::string& text)
{
    return std::filesystem::path(text);
}

std::size_t default_jobs()
{
    const unsigned int hardware = std::thread::hardware_concurrency();
    return hardware == 0 ? 4 : hardware;  // 0 means "unknown"
}

/* Returns nothing when the program should exit (help, or a usage error that
 * has already been printed); `exit_code` then holds the code. */
std::optional< Options > parse_options(int argc, char* argv[], int& exit_code)
{
    namespace po = boost::program_options;

    const std::string current_path = to_utf8(std::filesystem::current_path());

    po::options_description desc("Allowed options");
    // clang-format off
    desc.add_options()
        ("help,h", "show this help and exit")
        ("include,i", po::value< std::string >(),
            "directory searched recursively for pom files (default: the current directory)")
        ("output,o", po::value< std::string >(),
            "directory the report is written to (default: the include directory)")
        ("filter,f", po::value< std::string >()->default_value("filter.ini"),
            "filter rule file, one rule per line, '#' starts a comment")
        ("format", po::value< std::string >()->default_value("xlsx"),
            "report format; supported: xlsx")
        ("mode", po::value< std::string >()->default_value(
                     std::string(to_string(ConcurrencyMode::boost_thread_pool))),
            ("how pom files are read: " + concurrency_mode_list()).c_str())
        ("jobs,j", po::value< std::size_t >()->default_value(default_jobs()),
            "worker threads for the concurrent modes (>= 1)")
        ("log-file", po::value< std::string >()->default_value("filter.log"),
            "log file (rotated at 1 MiB, 3 files kept)")
        ("log-level", po::value< std::string >()->default_value("info"),
            "trace, debug, info, warn, err, critical or off");
    // clang-format on

    po::variables_map vm;
    try
    {
        po::store(po::parse_command_line(argc, argv, desc), vm);
        po::notify(vm);
    } catch (const po::error& e)
    {
        std::cerr << "error: " << e.what() << "\n\n" << desc << '\n';
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (vm.count("help"))
    {
        std::cout << desc << '\n';
        exit_code = exit_ok;
        return std::nullopt;
    }

    Options options;
    // the current directory is taken as a path, not round-tripped through a
    // narrow string, so a non-ASCII working directory survives on Windows
    options.include  = vm.count("include")
                           ? to_path(vm["include"].as< std::string >())
                           : std::filesystem::current_path();
    options.output   = vm.count("output")
                           ? to_path(vm["output"].as< std::string >())
                           : options.include;
    options.filter   = to_path(vm["filter"].as< std::string >());
    options.log_file = to_path(vm["log-file"].as< std::string >());
    options.format   = to_lower(vm["format"].as< std::string >());
    options.jobs     = vm["jobs"].as< std::size_t >();

    const std::string mode_text = to_lower(vm["mode"].as< std::string >());
    const auto        mode      = parse_concurrency_mode(mode_text);
    if (!mode)
    {
        std::cerr << "error: unknown or not built mode '" << mode_text
                  << "'; available: " << concurrency_mode_list() << '\n';
        exit_code = exit_usage;
        return std::nullopt;
    }
    options.mode = *mode;

    const std::string level_text =
        to_lower(vm["log-level"].as< std::string >());
    options.log_level = spdlog::level::from_str(level_text);
    // from_str() returns `off` for anything it does not know
    if (options.log_level == spdlog::level::off && level_text != "off")
    {
        std::cerr << "error: unknown log level '" << level_text << "'\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (options.jobs == 0)
    {
        std::cerr << "error: --jobs must be at least 1\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    if (!is_supported_format(options.format))
    {
        std::cerr << "error: unsupported format '" << options.format
                  << "'; supported: xlsx\n";
        exit_code = exit_usage;
        return std::nullopt;
    }

    return options;
}

int run(const Options& options)
{
    logger->info("deps_filter started: include={}, output={}, filter={}, "
                 "format={}, mode={}, jobs={}",
                 to_utf8(options.include), to_utf8(options.output),
                 to_utf8(options.filter), options.format,
                 to_string(options.mode), options.jobs);

    // read the rules first: a bad filter file should fail before any work
    const Filters_Vec filter_rules = import_filter(options.filter);

    const PomDiscovery discovery = find_pom_files(options.include);
    const Files_Vec&   pom_files = discovery.files;
    if (pom_files.empty())
    {
        logger->warn("no pom files found under {}", to_utf8(options.include));
    }

    const FileResults_Vec results =
        extract_all_dependencies(pom_files, options.mode, options.jobs);

    std::size_t failed = 0;
    for (const auto& result : results)
    {
        if (!result.ok())
        {
            ++failed;
            logger->error("failed to read {}: {}", to_utf8(result.file),
                          result.error);
        }
    }

    const Deps_Vec all_dependencies = merge_dependencies(results);
    logger->info("{} of {} pom files read, {} unique dependencies",
                 results.size() - failed, results.size(),
                 all_dependencies.size());

    const FilteredDependencies filtered =
        filter_dependencies(all_dependencies, filter_rules);

    const auto report =
        export_file(filtered, options.include, options.output, options.format);

    if (failed > 0 || !discovery.errors.empty())
    {
        logger->warn("report {} is incomplete: {} pom files could not be read, "
                     "{} directory walk errors",
                     to_utf8(report), failed, discovery.errors.size());
        return exit_partial_input;
    }
    logger->info("done");
    return exit_ok;
}
}  // namespace

int main(int argc, char* argv[])
{
#ifdef _WIN32
    // log and console output are UTF-8
    SetConsoleOutputCP(CP_UTF8);
#endif

    int  exit_code = exit_ok;
    auto options   = parse_options(argc, argv, exit_code);
    if (!options)
    {
        return exit_code;
    }

    try
    {
        init_logger(options->log_file, options->log_level);
    } catch (const std::exception& e)
    {
        std::cerr << "error: cannot set up logging to "
                  << to_utf8(options->log_file) << ": " << e.what() << '\n';
        return exit_failure;
    }

    try
    {
        exit_code = run(*options);
    } catch (const std::exception& e)
    {
        logger->critical("{}", e.what());
        exit_code = exit_failure;
    } catch (...)
    {
        logger->critical("unknown error");
        exit_code = exit_failure;
    }

    shutdown_logger();
    return exit_code;
}
