// Command line entry of deps_filter.

#include "app/options.h"
#include "core/filter_rules.h"
#include "core/logging.h"
#include "core/pom_finder.h"
#include "core/pom_reader.h"
#include "core/report.h"
#include "core/text.h"

#include <cstddef>
#include <exception>
#include <iostream>
#include <spdlog/spdlog.h>

#ifdef _WIN32
#    include <windows.h>
#endif

namespace deps_filter::app
{
namespace
{
/* How many failed files the end-of-run list names before it stops. */
constexpr std::size_t max_listed_failures = 20;

void log_missing_input(const PomResultList& results,
                       const PomDiscovery&  discovery)
{
    std::size_t listed = 0;
    std::size_t failed = 0;
    for (const auto& result : results)
    {
        if (!result.failed())
        {
            continue;
        }
        ++failed;
        if (listed < max_listed_failures)
        {
            ++listed;
            spdlog::warn("not in the report: {} ({})", to_utf8(result.file),
                         result.error);
        }
    }
    if (failed > listed)
    {
        spdlog::warn("not in the report: {} more pom files, see the errors "
                     "above",
                     failed - listed);
    }
    for (const auto& error : discovery.errors)
    {
        spdlog::warn("not searched: {}", error);
    }
}

int run(const Options& options)
{
    spdlog::info("deps_filter started: include={}, output={}, filter={}, "
                 "format={}, mode={}, jobs={}",
                 to_utf8(options.include), to_utf8(options.output),
                 to_utf8(options.filter), options.format,
                 to_string(options.mode), options.jobs);

    // read the rules first: a bad filter file should fail before any work
    const FilterRules rules = load_filter_rules(options.filter);

    const PomDiscovery discovery = find_pom_files(options.include);
    if (discovery.files.empty())
    {
        spdlog::warn("no pom files found under {}", to_utf8(options.include));
    }

    const PomResultList results =
        read_pom_files(discovery.files, options.mode, options.jobs);
    // one warning/error line per problem, in file order, after the parallel
    // read: the log is the same whatever the mode and job count
    log_pom_results(results);
    const PomReadSummary read = summarize(results);

    const DependencyList dependencies = merge_dependencies(results);
    const FilteredDependencies filtered =
        filter_dependencies(dependencies, rules);

    const auto report =
        write_report(filtered, options.include, options.output, options.format);

    spdlog::info("summary: {} pom files: {} read cleanly, {} read with "
                 "warnings ({} warnings in all), {} skipped as not a pom, "
                 "{} failed; {} directory walk errors",
                 read.files, read.clean, read.with_warnings, read.warnings,
                 read.not_a_pom, read.failed, discovery.errors.size());
    spdlog::info("summary: {} unique dependencies: {} new, {} confirmed",
                 dependencies.size(), filtered.new_deps.size(),
                 filtered.confirmed_deps.size());

    if (read.failed > 0 || !discovery.errors.empty())
    {
        // repeat what is missing at the end, where it is seen; the full
        // reasons are above, at the files themselves
        log_missing_input(results, discovery);
        spdlog::warn("report {} is incomplete: {} pom files could not be "
                     "read, {} directory walk errors",
                     to_utf8(report), read.failed, discovery.errors.size());
        return exit_partial_input;
    }
    spdlog::info("report {} is complete", to_utf8(report));
    return exit_ok;
}
}  // namespace
}  // namespace deps_filter::app

int main(int argc, char* argv[])
{
    using namespace deps_filter;
    using namespace deps_filter::app;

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
        spdlog::critical("{}", e.what());
        exit_code = exit_failure;
    } catch (...)
    {
        spdlog::critical("unknown error");
        exit_code = exit_failure;
    }

    shutdown_logger();
    return exit_code;
}
