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

#ifdef DEPS_FILTER_WITH_FOLLY
#    include <folly/logging/Init.h>
// folly only logs its own internals; deps_filter logs through spdlog
FOLLY_INIT_LOGGING_CONFIG(".=WARNING,folly=WARNING");
#endif

#ifdef _WIN32
#    include <windows.h>
#endif

namespace deps_filter::app
{
namespace
{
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

    std::size_t failed = 0;
    for (const auto& result : results)
    {
        if (!result.ok())
        {
            ++failed;
            spdlog::error("failed to read {}: {}", to_utf8(result.file),
                          result.error);
        }
    }

    const DependencyList dependencies = merge_dependencies(results);
    spdlog::info("{} of {} pom files read, {} unique dependencies",
                 results.size() - failed, results.size(), dependencies.size());

    const FilteredDependencies filtered =
        filter_dependencies(dependencies, rules);

    const auto report =
        write_report(filtered, options.include, options.output, options.format);

    if (failed > 0 || !discovery.errors.empty())
    {
        spdlog::warn("report {} is incomplete: {} pom files could not be "
                     "read, {} directory walk errors",
                     to_utf8(report), failed, discovery.errors.size());
        return exit_partial_input;
    }
    spdlog::info("done");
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
