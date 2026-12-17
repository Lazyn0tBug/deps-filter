// Command line entry of deps_filter.

#include "app/options.h"
#include "core/filter_rules.h"
#include "core/logging.h"
#include "core/pom_finder.h"
#include "core/pom_reader.h"
#include "core/pom_resolver.h"
#include "core/report.h"
#include "core/text.h"

#include <chrono>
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
#ifdef _WIN32
/* Console output in UTF-8 for the run. The code page belongs to the console,
 * not to the process, so it is put back on exit; otherwise the cmd window
 * keeps UTF-8 after deps_filter ends. */
class Utf8Console
{
    public:
        Utf8Console() : previous_ {GetConsoleOutputCP()}
        {
            if (previous_ != 0)  // 0: no console attached
            {
                SetConsoleOutputCP(CP_UTF8);
            }
        }
        ~Utf8Console()
        {
            if (previous_ != 0)
            {
                SetConsoleOutputCP(previous_);
            }
        }
        Utf8Console(const Utf8Console&)            = delete;
        Utf8Console& operator=(const Utf8Console&) = delete;

    private:
        UINT previous_;
};
#endif

/* Milliseconds since construction or the previous lap(). */
class Stopwatch
{
    public:
        long long lap()
        {
            const auto now = std::chrono::steady_clock::now();
            const auto ms  = std::chrono::duration_cast<
                std::chrono::milliseconds >(now - last_);
            last_ = now;
            return static_cast< long long >(ms.count());
        }

    private:
        std::chrono::steady_clock::time_point last_ {
            std::chrono::steady_clock::now()};
};

/* Set up logging. A log file the user named must open, or the run stops;
 * the default one may fail (say, a read-only current directory), and the
 * log then goes to the console alone. Returns false if there is no logger. */
bool start_logging(const Options& options)
{
    try
    {
        init_logger(options.log_file, options.log_level);
        return true;
    } catch (const std::exception& e)
    {
        if (options.log_file_given)
        {
            std::cerr << "error: cannot open log file "
                      << to_utf8(options.log_file) << ": " << e.what()
                      << '\n';
            return false;
        }
        try
        {
            init_logger({}, options.log_level);
        } catch (const std::exception& console_error)
        {
            std::cerr << "error: cannot set up logging: "
                      << console_error.what() << '\n';
            return false;
        }
        spdlog::warn("cannot open the default log file {}: {}; logging to "
                     "the console only",
                     to_utf8(options.log_file), e.what());
        return true;
    }
}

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
    spdlog::info("{} started: include={}, output={}, filter={}, format={}, "
                 "mode={}, jobs={}, log level={}",
                 version_text(), to_utf8(options.include),
                 to_utf8(options.output), to_utf8(options.filter),
                 options.format, to_string(options.mode), options.jobs,
                 spdlog::level::to_string_view(options.log_level));

    Stopwatch total;
    Stopwatch clock;

    // read the rules first: a bad filter file should fail before any work
    const FilterRules rules = load_filter_rules(options.filter);

    const PomDiscovery discovery = find_pom_files(options.include);
    const long long    walk_ms   = clock.lap();
    if (discovery.files.empty())
    {
        spdlog::warn("no pom files found under {}", to_utf8(options.include));
    }

    PomResultList results =
        read_pom_files(discovery.files, options.mode, options.jobs);
    // parents and ${...} need every pom, so this comes after the parallel
    // read, on this thread
    const ResolveSummary resolved = resolve_poms(results);
    const long long      read_ms  = clock.lap();
    // one warning/error line per problem, in file order, after the parallel
    // read: the log is the same whatever the mode and job count
    log_pom_results(results);
    const PomReadSummary read = summarize(results);

    DependencyList       dependencies = merge_dependencies(results);
    const DependencyList modules =
        drop_project_modules(dependencies, results);
    const OriginIndex    origins      = index_origins(results);
    const FilteredDependencies filtered =
        filter_dependencies(dependencies, rules);
    const RuleAudit audit     = audit_rules(rules, dependencies);
    const long long filter_ms = clock.lap();

    const auto report =
        write_report(filtered, origins, options.include, options.output,
                     options.format);
    const long long report_ms = clock.lap();

    spdlog::info("summary: {} pom files: {} read cleanly, {} read with "
                 "warnings ({} warnings in all), {} skipped as not a pom, "
                 "{} failed; {} places not searched",
                 read.files, read.clean, read.with_warnings, read.warnings,
                 read.not_a_pom, read.failed, discovery.errors.size());
    spdlog::info("summary: parents: {} found among the poms read, {} "
                 "outside them; ${{...}}: {} entries expanded, {} left as "
                 "written",
                 resolved.local_parents, resolved.external_parents,
                 resolved.expanded_entries, resolved.unexpanded_entries);
    spdlog::info("summary: {} unique dependencies: {} new, {} confirmed; "
                 "{} modules of this project left out",
                 dependencies.size(), filtered.new_deps.size(),
                 filtered.confirmed_deps.size(), modules.size());
    spdlog::info("summary: {} filter rules: {} decided no dependency, {} "
                 "dependencies would be decided the other way if case were "
                 "ignored",
                 rules.size(), audit.unused, audit.case_only);
    spdlog::info("summary: {} ms in all: rules and directory walk {} ms, "
                 "reading and resolving {} ms, merging and filtering {} ms, "
                 "report {} ms",
                 total.lap(), walk_ms, read_ms, filter_ms, report_ms);

    if (read.failed > 0 || !discovery.errors.empty())
    {
        // repeat what is missing at the end, where it is seen; the full
        // reasons are above, at the files themselves
        log_missing_input(results, discovery);
        spdlog::warn("report {} is incomplete: {} pom files could not be "
                     "read, {} places not searched",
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
    // log and console output are UTF-8 until main returns
    const Utf8Console utf8_console;
#endif

    int  exit_code = exit_ok;
    auto options   = parse_options(argc, argv, exit_code);
    if (!options)
    {
        return exit_code;
    }

    if (!start_logging(*options))
    {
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
